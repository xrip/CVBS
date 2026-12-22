# CVBS 1-Pin PWM and 16-Color VGA Video Driver

A low-resource video driver for 10-cent microcontrollers such as CH32V003 (RV32EC) and PY32F003 (ARM Cortex-M0+).

The repository provides two video outputs:
- **1-pin PWM monochrome NTSC 240p / PAL-50** (`core/`): uses one `TIM1` PWM pin through one resistor and one capacitor.
- **16-color RGBI VGA 640x480@60Hz** (`vga/`): uses separate hardware `HSYNC`, `VSYNC`, and 4 color pins driven by `TIM1_UP` DMA into `GPIO->ODR`.

Both backends include a portable C baseline, hand-tuned RV32EC and Cortex-M0+ assembly kernels, direct-register MCU HALs, and a QEMU verification harness.

## Features

- Outputs 240p non-interlaced NTSC (262 lines, 63.556 us per line) or compile-time PAL-50 (312 lines, 64.0 us per line).
- Uses one PWM pin with `TIM1` Repetition Counter (`RCR`) and DMA for jitter-free pixels, plus an 8-cycle/pixel CPU-fed fallback for chips without DMA.
- Supports three video modes inside 2 KB of SRAM:
  - Framebufferless scanline callback mode (0 bytes video buffer).
  - MS-DOS text mode with 1-byte cells (ASCII with bit-7 invert) or 2-byte cells (character with invert, underline, and blink).
  - 1bpp framebuffer mode with integer vertical scaling (reuses repeated lines without re-expanding) and optional inline drawing helpers.
- Uses a row-transposed 8x8 font (1024 B in Flash) and a 64-byte nibble lookup table in SRAM (default) for 0-wait lookups.
- Disables `CC2` interrupts during the 70 VSYNC and blanking lines to reduce ISR overhead.
- Provides an O(1) ring-scrolled console API (`ntsc_con_putc`, `ntsc_con_puts`, `ntsc_con_goto`, `ntsc_con_set_attr`, `ntsc_con_clear`).
- Uses direct register access with no vendor SDK dependency.

## Hardware Circuit

Connect one `TIM1` PWM output pin to a 75 Ohm composite video input through a simple RC filter:

```text
MCU TIM1 PWM ----[ 170 Ohm ]----+----> CVBS Video Out (75 Ohm load)
                                |
                           [ 330-470 pF ]
                                |
GND ----------------------------+----> Video GND
```

| MCU | Core | Default Clock | Output Pin | Timer and DMA |
| --- | --- | --- | --- | --- |
| CH32V003 | RV32EC (16 regs, no `M`) | 48 MHz (HSI + PLL) | `PD2` (`TIM1_CH1`) | `TIM1` + `DMA1_CH5`, `TIM2` line IRQ |
| PY32F003 | ARM Cortex-M0+ | 48 MHz (HSI + PLL) or 24 MHz | `PA1` (`TIM1_CH4`, AF13) | `TIM1` + `DMA1_CH1`, `TIM3` line IRQ |

At 48 MHz, `TIM1` runs at `ARR = 3` (12 MHz PWM carrier) and `RCR = 1` (8 cycles per pixel, 6 MHz pixel clock). One 256-pixel active line takes 42.7 us.

| `TIM1->CCRx` | Duty Cycle | Filtered Level (3.3 V VDD) | Signal Role |
| --- | --- | --- | --- |
| `0` | 0% | 0.00 V | HSYNC and VSYNC |
| `1` | 25% | 0.25 V | Black and blanking |
| `2` | 50% | 0.50 V | Dark gray (callback mode) |
| `3` | 75% | 0.75 V | Light gray (callback mode) |
| `4` | 100% | 1.00 V | White |

Each scanline buffer ends with one extra black duty byte (`NTSC_WIDTH + 1`). When DMA completes, output remains at black level for the front porch without a second interrupt.

### PY32F003 Silicon Notes (Measured on PY32F003F18P6TU @ 48 MHz)

- `DMA1` memory-to-peripheral transfers have a **14-cycle hardware floor** (`3.43 MHz` max with `PSIZE=16-bit`, `16` cycles / `3.00 MHz` with `TIM1_UP` + `PSIZE=32-bit`). Use `NTSC_HAL_USE_DMA=OFF` (`.ramfunc` CPU loop in 0-wait SRAM) for 256 px lines, or `NTSC_WIDTH <= 160` with DMA.
- Use a `150–180 Ω` series resistor (at 3.3 V) or `270–330 Ω` (at 5 V) with `220–330 pF` to GND on `PA1` (`TIM1_CH4`, AF13) to match PAL/NTSC 1.0 Vpp levels and filter the 12 MHz PWM carrier.

## Benchmarks (QEMU Trace + Cycle Model)

The harness runs real cross-compiled binaries in QEMU (`microbit` for Cortex-M0 and `sifive_e` for RV32EC). A Python script estimates hardware cycles from Cortex-M0+ TRM and QingKe V2A (0-wait) timing tables for one 256-pixel (32-column) scanline.

One NTSC line equals 3051 cycles at 48 MHz (1525 cycles at 24 MHz). The HBLANK window at 48 MHz is approximately 528 cycles.

| Target | Kernel | C Cycles | ASM Cycles | Speedup | 48 MHz Line % | 24 MHz Line % | Fits HBLANK |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| Cortex-M0+ | `1bpp` | 624 | 446 | 1.40x | 14.6% | 29.2% | Yes |
| Cortex-M0+ | `text1b` | 888 | 714 | 1.24x | 23.4% | 46.8% | No |
| Cortex-M0+ | `text2b` (row 7 underline) | 1365 | 859 | 1.59x | 28.2% | 56.3% | No |
| RV32EC | `1bpp` | 643 | 507 | 1.27x | 16.6% | 33.2% | Yes |
| RV32EC | `text1b` | 869 | 747 | 1.16x | 24.5% | 49.0% | No |
| RV32EC | `text2b` (row 7 underline) | 1271 | 916 | 1.39x | 30.0% | 60.1% | No |

### Estimated Free CPU Time (48 MHz, NTSC 240p)

One NTSC frame spans 262 lines (16.65 ms, 799,362 cycles at 48 MHz): 192 active lines and 70 blanking lines. The table below adds QEMU 0-wait render cycles, line IRQ overhead (with `CC2` gated off during blanking), and estimated 1-wait-state Flash and DMA bus contention margins (`NTSC_USE_ASM=ON`, `NTSC_LUT_IN_SRAM=ON`).

| Mode (48 MHz, DMA Enabled) | Render (0-wait) | Line IRQs + Bus Margin (est.) | Total Video Load | Free CPU Time | Equivalent Free Clock |
| --- | ---: | ---: | ---: | ---: | ---: |
| `1bpp` 256x64 (`scale_y = 3`) | 3.6% - 4.1% | 7% - 9% | ~11% - 13% | **~87% - 89%** | ~42 MHz |
| `1bpp` 256x192 (`scale_y = 1`) | 10.7% - 12.2% | 8% - 10% | ~19% - 22% | **~78% - 81%** | ~37 - 39 MHz |
| `text1b` 32x24 | 17.1% - 17.9% | 9% - 11% | ~26% - 29% | **~71% - 74%** | ~34 - 36 MHz |
| `text2b` 32x24 | 18.4% - 22.0% | 9% - 12% | ~27% - 34% | **~66% - 73%** | ~32 - 35 MHz |

- At **24 MHz** (0 Flash wait states, DMA enabled), rendering doubles in frame share. This leaves **~40% to 75% free CPU** depending on the mode.
- With **DMA disabled** (`NTSC_HAL_USE_DMA=OFF`), active lines consume 82% to 97% of CPU time. The 70 blanking lines remain free, leaving **~25% of each frame (~4.4 ms at 60 Hz, ~200,000 cycles at 48 MHz)** for application code.
- Real-time scheduling rule: keep `TIM2` (CH32V003) or `TIM3` (PY32F003) at the highest interrupt priority. Do not disable interrupts for more than 1 us during active lines, or horizontal jitter will appear. Run application logic in `main()` during the ~35 to 45 us active-line slices and the ~4.4 ms VBLANK window.

### Firmware Footprint (`NTSC_USE_ASM=ON`)

| Target | Configuration | Flash (`text + data`) | SRAM (`data + bss`) |
| --- | --- | ---: | ---: |
| `fw_ch32v003.elf` | NTSC, 32x24 1B text, ping-pong DMA, SRAM LUT | 5,276 B (32.2% of 16 KB) | 1,416 B (69.1% of 2 KB) |
| `fw_py32f003.elf` | NTSC, 32x24 2B DOS text, ping-pong DMA, SRAM LUT | 4,564 B (13.9% of 32 KB) | 2,180 B (53.2% of 4 KB) |
| `fw_vga_ch32v003.elf` | VGA 16-color, 20x25 DOS text, ping-pong DMA | 4,984 B (30.4% of 16 KB) | 1,516 B (74.0% of 2 KB) |
| `fw_vga_py32f003.elf` | VGA 16-color, 20x25 DOS text, ping-pong DMA | 4,268 B (13.0% of 32 KB) | 1,512 B (36.9% of 4 KB) |

## 16-Color VGA Module (`vga/`)

The VGA module outputs 640x480@60Hz timing (525 lines, 31.78 us per line) with separate negative-polarity `HSYNC` and `VSYNC` signals and 4-bit MS-DOS RGBI colors (`bit0=B`, `bit1=G`, `bit2=R`, `bit3=Intensity`).

- Hardware PWM generates `HSYNC` with zero CPU jitter, leaving only **1 IRQ per VGA line** (`CC2` at active video start).
- `TIM1_UP` triggers DMA at 8 MHz (6 cycles/pixel at 48 MHz) to stream 160 pixels + 1 trailing black byte directly into `GPIO->ODR`.
- Supports four modes: framebufferless 16-color callback, 20x25 16-color MS-DOS text (`char` + `bg<<4|fg`, O(1) ring scroll), 4bpp framebuffer (2 pixels/byte), and 1bpp tinted framebuffer.
- Repeated vertical rows (`scale_y >= 2`) reuse the active line buffer without re-rendering.

### VGA Pin Mapping (20-Pin Packages)

| MCU | RGBI Pins (`B, G, R, I`) | `HSYNC` (Hardware PWM) | `VSYNC` (GPIO) | DMA Channel |
| --- | --- | --- | --- | --- |
| CH32V003F4P6 | `PC0..PC3` (`GPIOC->OUTDR`) | `PD4` (`TIM2_CH1`) | `PD3` | `DMA1_CH5` (`TIM1_UP`) |
| PY32F003F6P6 | `PA0..PA3` (`GPIOA->ODR`) | `PA6` (`TIM3_CH1`, AF1) | `PB0` | `DMA1_CH1` (`TIM1_UP`) |

### VGA Benchmarks (160 px / 20 cols, 48 MHz)

| Target | Kernel | C Cycles | ASM Cycles | Speedup | 2x-Row Budget (3051 cyc) | Est. Free CPU (48 MHz DMA) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Cortex-M0+ | `vga4bpp` (SWAR) | 1053 | 589 | 1.79x | 19.3% | ~80% - 85% (`scale_y=4/8`) |
| Cortex-M0+ | `vgaTxt16` (20x25, 2x) | 1047 | 821 | 1.28x | 26.9% | ~64% - 70% |
| Cortex-M0+ | `vga1bpp` (tinted) | 519 | 424 | 1.22x | 13.9% | ~76% - 85% |
| RV32EC | `vga4bpp` (SWAR) | 963 | 565 | 1.70x | 18.5% | ~80% - 85% (`scale_y=4/8`) |
| RV32EC | `vgaTxt16` (20x25, 2x) | 856 | 780 | 1.10x | 25.6% | ~65% - 71% |
| RV32EC | `vga1bpp` (tinted) | 498 | 427 | 1.17x | 14.0% | ~76% - 85% |

## Repository Structure

```text
core/                 Portable C NTSC/PAL video engine, 8x8 font, console, 1bpp helpers
vga/                  Portable C 16-color VGA engine, 16-color DOS console, 4bpp helpers
arch/rv32ec/          Hand-tuned RV32EC assembly kernels for NTSC and 16-color VGA
arch/cortex_m0/       Hand-tuned Thumb-1 Cortex-M0+ assembly kernels for NTSC and VGA
hal/ch32v003/         Direct-register CH32V003 HALs and examples (NTSC and VGA)
hal/py32f003/         Direct-register PY32F003 HALs and examples (NTSC and VGA)
sim/                  QEMU platforms (microbit, sifive_e), tests, cycle analyzer
cmake/                ARM and RISC-V cross-compilation toolchain files
```

## Build Options

Pass these options to CMake:

| Option | Default | Effect |
| --- | --- | --- |
| `NTSC_USE_ASM` | `OFF` | Selects RV32EC or Cortex-M0+ assembly kernels instead of C |
| `NTSC_STANDARD_PAL` | `OFF` | Selects PAL-50 (312 lines) instead of NTSC 240p (262 lines) |
| `NTSC_DOUBLE_BUFFER` | `ON` | Uses a 2-line ping-pong buffer (`OFF` uses a single line) |
| `NTSC_HAL_USE_DMA` | `ON` | Uses `TIM1_UP` DMA (`OFF` uses the 8-cycle/pixel CPU loop) |
| `NTSC_LUT_IN_SRAM` | `ON` | Places the 64-byte nibble LUT in SRAM (`OFF` keeps it in Flash) |
| `NTSC_WIDTH` | `256` | Sets NTSC active horizontal width in pixels (multiple of 8) |
| `VGA_USE_ASM` | `OFF` | Selects RV32EC or Cortex-M0+ VGA assembly kernels instead of C |
| `VGA_DOUBLE_BUFFER` | `ON` | Uses a 2-line ping-pong VGA buffer (`OFF` uses a single line) |
| `VGA_LUT_IN_SRAM` | `ON` | Places the 128-byte VGA LUTs in SRAM (`OFF` keeps them in Flash) |
| `VGA_WIDTH` | `160` | Sets VGA active horizontal width in pixels (multiple of 8) |

## Build and Run Simulation

Install `arm-none-eabi-gcc`, `riscv-none-elf-gcc`, CMake, Ninja, Python 3, and QEMU (`qemu-system-arm` and `qemu-system-riscv32`).

Run the test suite, PPM frame renderer, and cycle analyzer:

```bash
python sim/run_sim.py --asm
```

The script verifies bit-exact equivalence between C and assembly kernels on both architectures. It saves rendered frames (`text1b`, `text2b`, `fb1bpp`, `callback`) as PPM images in `build/frames/`.

Build the CH32V003 NTSC or VGA firmware directly:

```bash
cmake -S . -B build/rv32ec -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/riscv-rv32ec.cmake -DNTSC_USE_ASM=ON -DVGA_USE_ASM=ON
cmake --build build/rv32ec --target fw_ch32v003.elf fw_vga_ch32v003.elf
```

Build the PY32F003 NTSC or VGA firmware directly:

```bash
cmake -S . -B build/arm-m0 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m0.cmake -DNTSC_USE_ASM=ON -DVGA_USE_ASM=ON
cmake --build build/arm-m0 --target fw_py32f003.elf fw_vga_py32f003.elf
```

## Minimal Example

```c
#include "ntsc_video.h"
#include "ntsc_console.h"
#include "ntsc_hal_ch32v003.h"

static ntsc_video_t video;
static uint8_t text_buf[32 * 24];

int main(void) {
    ntsc_init(&video);
    ntsc_set_text1b_mode(&video, text_buf, 32u, 24u);

    ntsc_console_t con;
    ntsc_con_init(&con, &video);
    ntsc_con_set_cursor(&con, 1u);
    ntsc_con_puts(&con, "CVBS 1-PIN PWM READY\n");

    ntsc_hal_ch32v003_init(&video);
    ntsc_hal_ch32v003_start();
    for (;;) {
        __asm__ volatile("wfi");
    }
}
```
