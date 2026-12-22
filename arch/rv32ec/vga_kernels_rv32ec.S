/*
 * Hand-tuned RV32EC (CH32V003 QingKe V2A) 16-color VGA scanline kernels.
 * Uses only x0..x15 and no M extension.
 */

    .section .text.vga_kernels_rv32ec, "ax", @progbits
    .option push
    .option rvc

/* =========================================================================
 * void vga_expand_4bpp_asm(uint8_t *dst, const uint8_t *src, uint32_t width_bytes)
 *   a0 = dst (4-byte aligned), a1 = src, a2 = width_bytes (2 pixels/byte)
 *   Uses zero-LUT SWAR to unpack 4 source bytes (8 pixels) into 2 words.
 * ========================================================================= */
    .macro RV_UNPACK_4PX_SWAR src_reg, dst_off
    andi    a4, \src_reg, 0xFF      /* [0 : 0 : 0 : b0] */
    slli    a5, \src_reg, 8
    and     a5, a5, s0              /* [0 : b1 : 0 : 0] */
    or      a4, a4, a5              /* [0 : b1 : 0 : b0] */
    srli    a5, a4, 4
    and     a5, a5, t2              /* [0 : p2 : 0 : p0] */
    and     a4, a4, t2
    slli    a4, a4, 8               /* [p3 : 0 : p1 : 0] */
    or      a4, a4, a5              /* [p3 : p2 : p1 : p0] */
    sw      a4, \dst_off(a0)
    .endm

    .global vga_expand_4bpp_asm
    .type vga_expand_4bpp_asm, @function
vga_expand_4bpp_asm:
    beqz    a2, .Lv4_ret_now
    andi    t0, a1, 3
    bnez    t0, .Lv4_byte_setup
    srli    t0, a2, 2
    beqz    t0, .Lv4_byte_setup

    addi    sp, sp, -4
    sw      s0, 0(sp)
    li      t2, 0x000F000F
    li      s0, 0x00FF0000

    /* Unroll 2x (8 source bytes = 16 pixels) when width_bytes >= 8. */
    srli    t0, a2, 3
    beqz    t0, .Lv4_word1_check
    slli    t0, t0, 3
    add     t1, a1, t0
    andi    a2, a2, 7

.Lv4_word2_loop:
    lw      t0, 0(a1)
    RV_UNPACK_4PX_SWAR t0, 0
    srli    t0, t0, 16
    RV_UNPACK_4PX_SWAR t0, 4
    lw      t0, 4(a1)
    RV_UNPACK_4PX_SWAR t0, 8
    srli    t0, t0, 16
    RV_UNPACK_4PX_SWAR t0, 12
    addi    a1, a1, 8
    addi    a0, a0, 16
    bne     a1, t1, .Lv4_word2_loop

.Lv4_word1_check:
    srli    t0, a2, 2
    beqz    t0, .Lv4_pop_tail
    lw      t0, 0(a1)
    RV_UNPACK_4PX_SWAR t0, 0
    srli    t0, t0, 16
    RV_UNPACK_4PX_SWAR t0, 4
    addi    a1, a1, 4
    addi    a0, a0, 8
    andi    a2, a2, 3

.Lv4_pop_tail:
    lw      s0, 0(sp)
    addi    sp, sp, 4
    beqz    a2, .Lv4_ret_now

.Lv4_byte_setup:
    add     t1, a1, a2
.Lv4_byte_loop:
    lbu     a4, 0(a1)
    srli    a5, a4, 4
    andi    a4, a4, 0x0F
    sb      a5, 0(a0)
    sb      a4, 1(a0)
    addi    a1, a1, 1
    addi    a0, a0, 2
    bne     a1, t1, .Lv4_byte_loop
.Lv4_ret_now:
    ret
    .size vga_expand_4bpp_asm, . - vga_expand_4bpp_asm


/* =========================================================================
 * void vga_render_text16_asm(uint8_t *dst, const uint8_t *row_cells,
 *                            const uint8_t *font_row, uint32_t cols)
 *   a0 = dst, a1 = row_cells (2 B/cell: [ch, bg<<4|fg]), a2 = font_row, a3 = cols
 * ========================================================================= */
    .macro RV_VGA_TEXT16_CELL idx
    lhu     t0, (\idx * 2)(a1)      /* lo = ch, hi = attr */
    srli    a4, t0, 6
    andi    a4, a4, 0x3C            /* (attr & 0x0F) * 4 */
    add     a4, s1, a4
    lw      t1, 0(a4)               /* t1 = fg4 */
    srli    a4, t0, 10
    andi    a4, a4, 0x3C            /* (attr >> 4) * 4 */
    add     a4, s1, a4
    lw      t2, 0(a4)               /* t2 = bg4 */
    xor     t1, t1, t2              /* t1 = diff4 = fg4 ^ bg4 */
    andi    a4, t0, 0x7F
    add     a4, a2, a4
    lbu     a4, 0(a4)               /* a4 = glyph */
    srli    a5, a4, 2
    andi    a5, a5, 0x3C
    add     a5, s0, a5
    lw      a5, 0(a5)               /* mask_hi */
    and     a5, a5, t1
    xor     a5, a5, t2
    sw      a5, (\idx * 8)(a0)
    slli    a4, a4, 2
    andi    a4, a4, 0x3C
    add     a4, s0, a4
    lw      a4, 0(a4)               /* mask_lo */
    and     a4, a4, t1
    xor     a4, a4, t2
    sw      a4, (\idx * 8 + 4)(a0)
    .endm

    .global vga_render_text16_asm
    .type vga_render_text16_asm, @function
vga_render_text16_asm:
    beqz    a3, .Lvt16_ret_now
    addi    sp, sp, -8
    sw      s0, 0(sp)
    sw      s1, 4(sp)
    la      s0, vga_nibble_mask_lut
    la      s1, vga_color_splat_lut

    andi    t0, a1, 1
    bnez    t0, .Lvt16_unaligned

    srli    t0, a3, 1
    beqz    t0, .Lvt16_tail
    slli    t0, t0, 2               /* 4 bytes per 2 cells */
    add     t0, a1, t0
    andi    a3, a3, 1
    /* Keep loop end pointer on stack while s0 and s1 hold both LUT bases. */
    addi    sp, sp, -4
    sw      t0, 0(sp)

.Lvt16_loop2:
    RV_VGA_TEXT16_CELL 0
    RV_VGA_TEXT16_CELL 1
    lw      t0, 0(sp)
    addi    a1, a1, 4
    addi    a0, a0, 16
    bne     a1, t0, .Lvt16_loop2

    addi    sp, sp, 4
    beqz    a3, .Lvt16_pop
.Lvt16_tail:
    RV_VGA_TEXT16_CELL 0
    j       .Lvt16_pop

.Lvt16_unaligned:
    slli    a3, a3, 1
    add     a3, a1, a3
.Lvt16_unaligned_loop:
    lbu     a4, 0(a1)
    lbu     t0, 1(a1)
    andi    a4, a4, 0x7F
    add     a4, a2, a4
    lbu     a4, 0(a4)
    andi    t1, t0, 0x0F
    slli    t1, t1, 2
    add     t1, s1, t1
    lw      t1, 0(t1)
    srli    t2, t0, 4
    slli    t2, t2, 2
    add     t2, s1, t2
    lw      t2, 0(t2)
    xor     t1, t1, t2
    srli    a5, a4, 2
    andi    a5, a5, 0x3C
    add     a5, s0, a5
    lw      a5, 0(a5)
    and     a5, a5, t1
    xor     a5, a5, t2
    sw      a5, 0(a0)
    slli    a4, a4, 2
    andi    a4, a4, 0x3C
    add     a4, s0, a4
    lw      a4, 0(a4)
    and     a4, a4, t1
    xor     a4, a4, t2
    sw      a4, 4(a0)
    addi    a1, a1, 2
    addi    a0, a0, 8
    bne     a1, a3, .Lvt16_unaligned_loop

.Lvt16_pop:
    lw      s0, 0(sp)
    lw      s1, 4(sp)
    addi    sp, sp, 8
.Lvt16_ret_now:
    ret
    .size vga_render_text16_asm, . - vga_render_text16_asm


/* =========================================================================
 * void vga_expand_1bpp_asm(uint8_t *dst, const uint8_t *src,
 *                          uint32_t width_bytes, uint32_t fg_bg_attr)
 *   a0 = dst, a1 = src, a2 = width_bytes, a3 = (bg << 4) | fg
 * ========================================================================= */
    .macro RV_VGA_1BPP_NIBBLE shift_op, shift_amt, dst_off
    \shift_op a4, t0, \shift_amt
    andi    a4, a4, 0x3C
    add     a4, s0, a4
    lw      a4, 0(a4)
    and     a4, a4, t1
    xor     a4, a4, t2
    sw      a4, \dst_off(a0)
    .endm

    .global vga_expand_1bpp_asm
    .type vga_expand_1bpp_asm, @function
vga_expand_1bpp_asm:
    beqz    a2, .Lv1_ret_now
    addi    sp, sp, -8
    sw      s0, 0(sp)
    sw      s1, 4(sp)

    la      s1, vga_color_splat_lut
    andi    t1, a3, 0x0F
    slli    t1, t1, 2
    add     t1, s1, t1
    lw      t1, 0(t1)               /* t1 = fg4 */
    srli    t2, a3, 4
    andi    t2, t2, 0x0F
    slli    t2, t2, 2
    add     t2, s1, t2
    lw      t2, 0(t2)               /* t2 = bg4 */
    xor     t1, t1, t2              /* t1 = diff4 */
    la      s0, vga_nibble_mask_lut

    andi    t0, a1, 3
    bnez    t0, .Lv1_byte_setup
    srli    t0, a2, 2
    beqz    t0, .Lv1_byte_setup
    slli    t0, t0, 2
    add     s1, a1, t0              /* s1 = src_end4 */
    andi    a2, a2, 3

.Lv1_word_loop:
    lw      t0, 0(a1)               /* 4 bytes = 32 pixels */
    RV_VGA_1BPP_NIBBLE srli, 2,  0
    RV_VGA_1BPP_NIBBLE slli, 2,  4
    RV_VGA_1BPP_NIBBLE srli, 10, 8
    RV_VGA_1BPP_NIBBLE srli, 6,  12
    RV_VGA_1BPP_NIBBLE srli, 18, 16
    RV_VGA_1BPP_NIBBLE srli, 14, 20
    RV_VGA_1BPP_NIBBLE srli, 26, 24
    RV_VGA_1BPP_NIBBLE srli, 22, 28
    addi    a1, a1, 4
    addi    a0, a0, 32
    bne     a1, s1, .Lv1_word_loop

    beqz    a2, .Lv1_pop

.Lv1_byte_setup:
    add     s1, a1, a2
.Lv1_byte_loop:
    lbu     t0, 0(a1)
    RV_VGA_1BPP_NIBBLE srli, 2, 0
    RV_VGA_1BPP_NIBBLE slli, 2, 4
    addi    a1, a1, 1
    addi    a0, a0, 8
    bne     a1, s1, .Lv1_byte_loop

.Lv1_pop:
    lw      s0, 0(sp)
    lw      s1, 4(sp)
    addi    sp, sp, 8
.Lv1_ret_now:
    ret
    .size vga_expand_1bpp_asm, . - vga_expand_1bpp_asm

    .option pop
