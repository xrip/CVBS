#!/usr/bin/env python3
"""Build, emulate in QEMU, render PPM frames, and compute hardware cycle counts."""

import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
FRAMES_DIR = BUILD / "frames"

QEMU_ARM = r"C:\Program Files\qemu\qemu-system-arm.exe"
QEMU_RV32 = r"C:\Program Files\qemu\qemu-system-riscv32.exe"

# Scanline budget: 63.556 us at 48 MHz = 3051 cycles; at 24 MHz = 1525 cycles.
# HBLANK window (HSYNC + back porch + front porch ~11 us) at 48 MHz = ~528 cycles.
CYCLES_LINE_48MHZ = 3051
CYCLES_LINE_24MHZ = 1525
CYCLES_HBLANK_48MHZ = 528


def run_cmd(cmd, cwd=None, check=True):
    res = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if check and res.returncode != 0:
        print(f"COMMAND FAILED: {' '.join(map(str, cmd))}", file=sys.stderr)
        print(res.stdout, file=sys.stderr)
        print(res.stderr, file=sys.stderr)
        sys.exit(res.returncode)
    return res


def build_target(name, toolchain_file, use_asm=False):
    bdir = BUILD / name
    bdir.mkdir(parents=True, exist_ok=True)
    run_cmd([
        "cmake", "-S", str(ROOT), "-B", str(bdir), "-G", "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={ROOT / 'cmake' / toolchain_file}",
        f"-DNTSC_USE_ASM={'ON' if use_asm else 'OFF'}",
        f"-DVGA_USE_ASM={'ON' if use_asm else 'OFF'}",
    ])
    run_cmd(["cmake", "--build", str(bdir)])
    return bdir


def run_qemu(cmd, out_file, timeout_s=30):
    """Run QEMU with output routed to out_file; stop cleanly after SIM_DONE."""
    if out_file.exists():
        out_file.unlink()
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    t0 = time.monotonic()
    saw_done = False
    text = ""
    while True:
        if out_file.exists():
            text = out_file.read_text(encoding="latin1", errors="replace")
            if "SIM_DONE" in text:
                saw_done = True
                break
        if proc.poll() is not None:
            if out_file.exists():
                text = out_file.read_text(encoding="latin1", errors="replace")
                saw_done = "SIM_DONE" in text
            break
        if time.monotonic() - t0 > timeout_s:
            proc.kill()
            raise RuntimeError(f"QEMU timed out: {' '.join(cmd)}")
        time.sleep(0.05)

    if saw_done:
        proc.terminate()
        try:
            proc.wait(timeout=2.0)
        except subprocess.TimeoutExpired:
            proc.kill()
        if out_file.exists():
            text = out_file.read_text(encoding="latin1", errors="replace")
    stderr_text = proc.stderr.read() if proc.stderr else ""
    return text, stderr_text, saw_done


def save_frames(arch_tag, output_text):
    FRAMES_DIR.mkdir(parents=True, exist_ok=True)
    # Map PWM duty values 0..4 to RGB grayscale brightness.
    duty_to_luma = {
        "0": 0,    # Sync
        "1": 0,    # Black (0.25 V)
        "2": 85,   # Dark gray (0.50 V)
        "3": 170,  # Light gray (0.75 V)
        "4": 255,  # White (1.00 V)
    }
    # Classic 4-bit RGBI palette (bit0=B, bit1=G, bit2=R, bit3=Intensity).
    rgbi_palette = {
        "0": (0, 0, 0),       "1": (0, 0, 170),     "2": (0, 170, 0),     "3": (0, 170, 170),
        "4": (170, 0, 0),     "5": (170, 0, 170),   "6": (170, 170, 0),   "7": (170, 170, 170),
        "8": (85, 85, 85),    "9": (85, 85, 255),   "A": (85, 255, 85),   "B": (85, 255, 255),
        "C": (255, 85, 85),   "D": (255, 85, 255),  "E": (255, 255, 85),  "F": (255, 255, 255),
    }
    saved = []
    lines = output_text.splitlines()
    i = 0
    while i < len(lines):
        if lines[i].startswith("FRAME_BEGIN ") or lines[i].startswith("FRAME_RGBI_BEGIN "):
            is_rgbi = lines[i].startswith("FRAME_RGBI_BEGIN ")
            parts = lines[i].split()
            tag, w, h = parts[1], int(parts[2]), int(parts[3])
            i += 1
            rows = []
            while i < len(lines) and not lines[i].startswith("FRAME_END"):
                row = lines[i].strip()
                if len(row) == w:
                    rows.append(row)
                i += 1
            if len(rows) == h:
                ppm_path = FRAMES_DIR / f"{arch_tag}_{tag}.ppm"
                buf = bytearray()
                for r in rows:
                    for ch in r:
                        if is_rgbi:
                            buf.extend(rgbi_palette.get(ch, (0, 0, 0)))
                        else:
                            v = duty_to_luma.get(ch, 0)
                            buf.extend((v, v, v))
                with open(ppm_path, "wb") as f:
                    f.write(f"P6\n{w} {h}\n255\n".encode("ascii"))
                    f.write(buf)
                saved.append(ppm_path)
        i += 1
    return saved


def parse_objdump(objdump_exe, elf_path):
    """Parse disassembly into function bounds and per-PC instruction records."""
    res = run_cmd([objdump_exe, "-d", str(elf_path)])
    funcs = {}
    insns = {}
    cur_func = None
    func_re = re.compile(r"^([0-9a-fA-F]+)\s+<([^>]+)>:")
    insn_re = re.compile(r"^\s*([0-9a-fA-F]+):\s+([0-9a-fA-F ]+?)\s{2,}([a-zA-Z0-9_.]+)(?:\s+(.*))?$")

    for line in res.stdout.splitlines():
        m = func_re.match(line)
        if m:
            addr = int(m.group(1), 16)
            name = m.group(2)
            cur_func = name
            funcs[name] = {"start": addr, "end": addr, "pcs": []}
            continue
        m = insn_re.match(line)
        if m and cur_func is not None:
            pc = int(m.group(1), 16)
            raw_hex = m.group(2).strip().replace(" ", "")
            size = len(raw_hex) // 2
            mnem = m.group(3).lower()
            ops = (m.group(4) or "").split(";")[0].split("#")[0].strip()
            insns[pc] = {
                "pc": pc,
                "size": size,
                "next_pc": pc + size,
                "mnem": mnem,
                "ops": ops,
                "func": cur_func,
            }
            funcs[cur_func]["pcs"].append(pc)
            funcs[cur_func]["end"] = max(funcs[cur_func]["end"], pc + size)
    return funcs, insns


def cortex_m0p_cycles(insn, taken=False):
    """ARM Cortex-M0+ TRM Table 3-1 instruction cycle timing (0-wait)."""
    m = insn["mnem"]
    ops = insn["ops"]
    base = m.split(".")[0]

    if base in ("push", "pop", "ldmia", "stmia", "ldm", "stm"):
        reg_count = ops.count(",") + 1 if "{" in ops else 1
        if base == "pop" and "pc" in ops.lower():
            return 3 + reg_count
        return 1 + reg_count
    if base in ("ldr", "ldrb", "ldrh", "ldrsb", "ldrsh", "str", "strb", "strh"):
        return 2
    if base in ("bl", "blx"):
        return 3
    if base in ("bx", "b"):
        return 2
    if base.startswith("b") and base not in ("bic", "bics", "bkpt"):
        return 2 if taken else 1
    return 1


def qingke_v2a_cycles(insn, taken=False):
    """WCH QingKe V2A (CH32V003 RV32EC) instruction cycle timing (0-wait)."""
    m = insn["mnem"]
    if m.startswith("c."):
        m = m[2:]
    if m in ("lw", "lh", "lhu", "lb", "lbu", "sw", "sh", "sb", "lwsp", "swsp"):
        return 2
    if m in ("j", "jr", "jal", "jalr", "ret"):
        return 2
    if m in ("beq", "bne", "blt", "bge", "bltu", "bgeu", "beqz", "bnez"):
        return 2 if taken else 1
    return 1


def is_branch_or_jump(arch, mnem):
    m = mnem.lower()
    if arch == "arm":
        base = m.split(".")[0]
        if base in ("b", "bl", "blx", "bx"):
            return True
        if base.startswith("b") and base not in ("bic", "bics", "bkpt"):
            return True
        if base == "pop":
            return True
        return False
    else:
        if m.startswith("c."):
            m = m[2:]
        return m in ("j", "jr", "jal", "jalr", "ret",
                     "beq", "bne", "blt", "bge", "bltu", "bgeu", "beqz", "bnez")


def analyze_trace(arch, trace_path, funcs, insns):
    """Compute exact dynamic instruction count and hardware cycles per benchmark."""
    # QEMU 10 -d nochain,exec emits lines containing [flags/pc/...] or Trace ... [00000000/pc/...]
    pc_re = re.compile(r"\[[0-9a-fA-F]+/([0-9a-fA-F]+)/")
    exec_pcs = []
    with open(trace_path, "r", encoding="latin1", errors="replace") as f:
        for line in f:
            if line.startswith("Trace "):
                m = pc_re.search(line)
                if m:
                    exec_pcs.append(int(m.group(1), 16) & ~1)

    bench_map = {
        "sim_bench_1bpp_c": ("1bpp (C)", "ntsc_expand_1bpp_c"),
        "sim_bench_text1b_c": ("text1b (C)", "ntsc_render_text1b_c"),
        "sim_bench_text2b_c": ("text2b (C)", "ntsc_render_text2b_c"),
        "sim_bench_1bpp_asm": ("1bpp (ASM)", "ntsc_expand_1bpp_asm"),
        "sim_bench_text1b_asm": ("text1b (ASM)", "ntsc_render_text1b_asm"),
        "sim_bench_text2b_asm": ("text2b (ASM)", "ntsc_render_text2b_asm"),
        "sim_bench_vga_4bpp_c": ("vga4bpp (C)", "vga_expand_4bpp_c"),
        "sim_bench_vga_text16_c": ("vgaTxt16 (C)", "vga_render_text16_c"),
        "sim_bench_vga_1bpp_c": ("vga1bpp (C)", "vga_expand_1bpp_c"),
        "sim_bench_vga_4bpp_asm": ("vga4bpp (ASM)", "vga_expand_4bpp_asm"),
        "sim_bench_vga_text16_asm": ("vgaTxt16 (ASM)", "vga_render_text16_asm"),
        "sim_bench_vga_1bpp_asm": ("vga1bpp (ASM)", "vga_expand_1bpp_asm"),
    }

    start_to_bench = {}
    for wname, (label, kname) in bench_map.items():
        if wname in funcs and kname in funcs:
            start_to_bench[funcs[wname]["start"]] = (label, kname)

    end_pc = funcs["sim_bench_end"]["start"] if "sim_bench_end" in funcs else -1
    cost_fn = cortex_m0p_cycles if arch == "arm" else qingke_v2a_cycles

    results = {}
    active_label = None
    active_kernel = None

    n_blocks = len(exec_pcs)
    for idx, bpc in enumerate(exec_pcs):
        if bpc in start_to_bench:
            active_label, active_kernel = start_to_bench[bpc]
            results[active_label] = {"insns": 0, "cycles": 0, "kernel": active_kernel}
            continue
        if bpc == end_pc:
            active_label = None
            active_kernel = None
            continue
        if active_kernel is None:
            continue

        kinfo = funcs[active_kernel]
        if not (kinfo["start"] <= bpc < kinfo["end"]):
            continue

        next_pc = exec_pcs[idx + 1] if (idx + 1) < n_blocks else -1
        # With one-insn-per-tb=on, each trace entry is a single instruction.
        ins = insns.get(bpc)
        if ins is None or ins["func"] != active_kernel:
            continue
        results[active_label]["insns"] += 1
        taken = is_branch_or_jump(arch, ins["mnem"]) and (next_pc != ins["next_pc"])
        results[active_label]["cycles"] += cost_fn(ins, taken=taken)

    return results


def print_report(title, results, size_out, is_vga=False):
    if is_vga:
        # 2x vertically repeated VGA row = 63.556 us (3051 cyc @ 48 MHz, 1525 @ 24 MHz).
        print(f"\n=== {title} (160 px / 20 cols 16-color VGA scanline) ===")
        print(f"{'Kernel':<14} {'Insns':>7} {'Cycles':>7} {'1-line%':>8} {'2x-row%':>8}")
        print("-" * 50)
        for label, stats in results.items():
            cyc = stats["cycles"]
            pct1 = 100.0 * cyc / 1525.0
            pct2 = 100.0 * cyc / 3051.0
            print(f"{label:<14} {stats['insns']:>7} {cyc:>7} {pct1:>7.1f}% {pct2:>7.1f}%")
    else:
        print(f"\n=== {title} (256 px / 32 cols scanline) ===")
        print(f"{'Kernel':<14} {'Insns':>7} {'Cycles':>7} {'48MHz %':>8} {'24MHz %':>8} {'HBLANK?':>8}")
        print("-" * 58)
        for label, stats in results.items():
            cyc = stats["cycles"]
            pct48 = 100.0 * cyc / CYCLES_LINE_48MHZ
            pct24 = 100.0 * cyc / CYCLES_LINE_24MHZ
            hblank = "YES" if cyc <= CYCLES_HBLANK_48MHZ else "no"
            print(f"{label:<14} {stats['insns']:>7} {cyc:>7} {pct48:>7.1f}% {pct24:>7.1f}% {hblank:>8}")
    print("\nSection sizes:")
    print(size_out.strip())


def run_suite(arch, build_name, toolchain, elf_name, bench_elf_name, objdump_exe, size_exe,
              qemu_cmd_fn, use_asm=False, is_vga=False, do_build=True):
    bdir = build_target(build_name, toolchain, use_asm=use_asm) if do_build else (BUILD / build_name)
    elf = bdir / elf_name
    bench_elf = bdir / bench_elf_name
    suffix = "vga" if is_vga else "ntsc"
    trace_log = bdir / f"qemu_trace_{suffix}.log"
    out_file = bdir / f"sim_out_{suffix}.txt"
    bench_out = bdir / f"sim_bench_out_{suffix}.txt"
    if trace_log.exists():
        trace_log.unlink()

    out, err, saw_done = run_qemu(qemu_cmd_fn(elf, None, out_file), out_file)
    if "SIM_PASS" not in out or not saw_done:
        print(f"[{build_name}/{suffix}] FUNCTIONAL SIMULATION FAILED", file=sys.stderr)
        print(out[:2000], file=sys.stderr)
        print(err[:2000], file=sys.stderr)
        sys.exit(1)
    frames = save_frames(build_name, out)

    b_out, b_err, b_done = run_qemu(qemu_cmd_fn(bench_elf, trace_log, bench_out), bench_out)
    if "SIM_PASS" not in b_out or not b_done:
        print(f"[{build_name}/{suffix}] BENCHMARK SIMULATION FAILED", file=sys.stderr)
        print(b_out[:2000], file=sys.stderr)
        print(b_err[:2000], file=sys.stderr)
        sys.exit(1)

    funcs, insns = parse_objdump(objdump_exe, bench_elf)
    results = analyze_trace(arch, trace_log, funcs, insns)
    size_res = run_cmd([size_exe, str(elf)])
    print_report(f"{build_name} [{suffix}]", results, size_res.stdout, is_vga=is_vga)
    print(f"Saved {len(frames)} PPM frames to {FRAMES_DIR}")
    return results


def main():
    use_asm = "--asm" in sys.argv
    only_vga = "--vga-only" in sys.argv
    only_ntsc = "--ntsc-only" in sys.argv

    arm_qemu = lambda elf, trace, out_f: [
        QEMU_ARM, "-M", "microbit",
        "-accel", "tcg,one-insn-per-tb=on",
        "-display", "none", "-monitor", "none",
        "-serial", f"file:{out_f}",
        "-kernel", str(elf),
    ] + (["-d", "nochain,exec", "-D", str(trace)] if trace is not None else [])

    rv_qemu = lambda elf, trace, out_f: [
        QEMU_RV32, "-M", "sifive_e",
        "-accel", "tcg,one-insn-per-tb=on",
        "-display", "none", "-monitor", "none",
        "-serial", f"file:{out_f}",
        "-kernel", str(elf),
    ] + (["-d", "nochain,exec", "-D", str(trace)] if trace is not None else [])

    if not only_vga:
        run_suite("arm", "arm-m0", "arm-cortex-m0.cmake", "sim_m0.elf", "sim_bench_m0.elf",
                  "arm-none-eabi-objdump", "arm-none-eabi-size", arm_qemu, use_asm=use_asm)
        run_suite("rv32", "rv32ec", "riscv-rv32ec.cmake", "sim_rv32ec.elf", "sim_bench_rv32ec.elf",
                  "riscv-none-elf-objdump", "riscv-none-elf-size", rv_qemu, use_asm=use_asm)
    if not only_ntsc:
        run_suite("arm", "arm-m0", "arm-cortex-m0.cmake", "sim_vga_m0.elf", "sim_vga_bench_m0.elf",
                  "arm-none-eabi-objdump", "arm-none-eabi-size", arm_qemu,
                  use_asm=use_asm, is_vga=True, do_build=only_vga)
        run_suite("rv32", "rv32ec", "riscv-rv32ec.cmake", "sim_vga_rv32ec.elf", "sim_vga_bench_rv32ec.elf",
                  "riscv-none-elf-objdump", "riscv-none-elf-size", rv_qemu,
                  use_asm=use_asm, is_vga=True, do_build=only_vga)


if __name__ == "__main__":
    main()
