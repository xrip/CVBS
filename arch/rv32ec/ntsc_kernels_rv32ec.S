/*
 * Hand-tuned RV32EC (CH32V003 QingKe V2A) scanline kernels.
 * Uses only x0..x15 (zero, ra, sp, t0-t2, s0-s1, a0-a5) and no M extension.
 */

    .section .text.ntsc_kernels_rv32ec, "ax", @progbits
    .option push
    .option rvc

/* =========================================================================
 * void ntsc_expand_1bpp_asm(uint8_t *dst, const uint8_t *src,
 *                           uint32_t width_bytes, const uint32_t *lut)
 *   a0 = dst (4-byte aligned), a1 = src, a2 = width_bytes, a3 = lut (64 B)
 * ========================================================================= */
    .global ntsc_expand_1bpp_asm
    .type ntsc_expand_1bpp_asm, @function
ntsc_expand_1bpp_asm:
    beqz    a2, .L1bpp_done
    andi    t0, a1, 3
    bnez    t0, .L1bpp_byte_setup
    srli    t0, a2, 2
    beqz    t0, .L1bpp_byte_setup
    slli    t0, t0, 2
    add     t1, a1, t0              /* t1 = src_end4 */
    andi    a2, a2, 3

.L1bpp_word_loop:
    lw      t0, 0(a1)               /* load 4 bytes = 32 pixels */

    /* Byte 0 */
    srli    a4, t0, 2
    andi    a4, a4, 0x3C
    add     a4, a3, a4
    lw      a4, 0(a4)
    slli    a5, t0, 2
    andi    a5, a5, 0x3C
    sw      a4, 0(a0)
    add     a5, a3, a5
    lw      a5, 0(a5)
    sw      a5, 4(a0)

    /* Byte 1 */
    srli    a4, t0, 10
    andi    a4, a4, 0x3C
    add     a4, a3, a4
    lw      a4, 0(a4)
    srli    a5, t0, 6
    andi    a5, a5, 0x3C
    sw      a4, 8(a0)
    add     a5, a3, a5
    lw      a5, 0(a5)
    sw      a5, 12(a0)

    /* Byte 2 */
    srli    a4, t0, 18
    andi    a4, a4, 0x3C
    add     a4, a3, a4
    lw      a4, 0(a4)
    srli    a5, t0, 14
    andi    a5, a5, 0x3C
    sw      a4, 16(a0)
    add     a5, a3, a5
    lw      a5, 0(a5)
    sw      a5, 20(a0)

    /* Byte 3 */
    srli    a4, t0, 26
    andi    a4, a4, 0x3C
    add     a4, a3, a4
    lw      a4, 0(a4)
    srli    a5, t0, 22
    andi    a5, a5, 0x3C
    sw      a4, 24(a0)
    add     a5, a3, a5
    lw      a5, 0(a5)
    sw      a5, 28(a0)

    addi    a1, a1, 4
    addi    a0, a0, 32
    bne     a1, t1, .L1bpp_word_loop

    beqz    a2, .L1bpp_done

.L1bpp_byte_setup:
    add     t1, a1, a2
.L1bpp_byte_loop:
    lbu     t0, 0(a1)
    srli    a4, t0, 2
    andi    a4, a4, 0x3C
    add     a4, a3, a4
    lw      a4, 0(a4)
    slli    a5, t0, 2
    andi    a5, a5, 0x3C
    sw      a4, 0(a0)
    add     a5, a3, a5
    lw      a5, 0(a5)
    sw      a5, 4(a0)
    addi    a1, a1, 1
    addi    a0, a0, 8
    bne     a1, t1, .L1bpp_byte_loop

.L1bpp_done:
    ret
    .size ntsc_expand_1bpp_asm, . - ntsc_expand_1bpp_asm


/* =========================================================================
 * void ntsc_render_text1b_asm(uint8_t *dst, const uint8_t *row_cells,
 *                             const uint8_t *font_row, uint32_t cols)
 * ========================================================================= */
    .macro RV_TEXT1B_CHAR idx
    lb      a4, \idx(a1)            /* bit 7 sign-extends to bits 31..7 */
    srai    t0, a4, 31
    andi    a4, a4, 0x7F
    add     a4, a2, a4
    lbu     a4, 0(a4)
    xor     a4, a4, t0
    srli    a5, a4, 2
    andi    a5, a5, 0x3C
    add     a5, t1, a5
    lw      a5, 0(a5)
    slli    a4, a4, 2
    andi    a4, a4, 0x3C
    sw      a5, (\idx * 8)(a0)
    add     a4, t1, a4
    lw      a4, 0(a4)
    sw      a4, (\idx * 8 + 4)(a0)
    .endm

    .global ntsc_render_text1b_asm
    .type ntsc_render_text1b_asm, @function
ntsc_render_text1b_asm:
    beqz    a3, .Ltxt1b_done
    la      t1, ntsc_nibble_lut
    srli    t0, a3, 2
    beqz    t0, .Ltxt1b_tail_setup
    slli    t0, t0, 2
    add     t2, a1, t0
    andi    a3, a3, 3

.Ltxt1b_loop4:
    RV_TEXT1B_CHAR 0
    RV_TEXT1B_CHAR 1
    RV_TEXT1B_CHAR 2
    RV_TEXT1B_CHAR 3
    addi    a1, a1, 4
    addi    a0, a0, 32
    bne     a1, t2, .Ltxt1b_loop4

    beqz    a3, .Ltxt1b_done

.Ltxt1b_tail_setup:
    add     t2, a1, a3
.Ltxt1b_tail:
    RV_TEXT1B_CHAR 0
    addi    a1, a1, 1
    addi    a0, a0, 8
    bne     a1, t2, .Ltxt1b_tail

.Ltxt1b_done:
    ret
    .size ntsc_render_text1b_asm, . - ntsc_render_text1b_asm


/* =========================================================================
 * void ntsc_render_text2b_asm(uint8_t *dst, const uint8_t *row_cells,
 *                             const uint8_t *font_row, uint32_t cols_and_flags)
 *   Specializes rows 0..6 (invert only), row 7 without blink (underline+invert),
 *   and full blink+underline+invert, all branchless inside the inner loop.
 * ========================================================================= */
    .macro RV_EMIT_GLYPH idx
    srli    a5, a4, 2
    andi    a5, a5, 0x3C
    add     a5, t1, a5
    lw      a5, 0(a5)
    slli    a4, a4, 2
    andi    a4, a4, 0x3C
    sw      a5, (\idx * 8)(a0)
    add     a4, t1, a4
    lw      a4, 0(a4)
    sw      a4, (\idx * 8 + 4)(a0)
    .endm

    .macro RV_TEXT2B_INV_CELL idx
    lhu     t0, (\idx * 2)(a1)
    andi    a4, t0, 0x7F
    add     a4, a2, a4
    lbu     a4, 0(a4)
    slli    a5, t0, 23
    srai    a5, a5, 31              /* bit 8 = NTSC_ATTR_INVERT */
    xor     a4, a4, a5
    RV_EMIT_GLYPH \idx
    .endm

    .macro RV_TEXT2B_UL_CELL idx
    lhu     t0, (\idx * 2)(a1)
    andi    a4, t0, 0x7F
    add     a4, a2, a4
    lbu     a4, 0(a4)
    slli    a5, t0, 22
    srai    a5, a5, 31              /* bit 9 = NTSC_ATTR_UNDERLINE */
    or      a4, a4, a5
    slli    a5, t0, 23
    srai    a5, a5, 31              /* bit 8 = NTSC_ATTR_INVERT */
    xor     a4, a4, a5
    RV_EMIT_GLYPH \idx
    .endm

    .macro RV_TEXT2B_FULL_CELL idx
    lhu     t0, (\idx * 2)(a1)
    andi    a4, t0, 0x7F
    add     a4, a2, a4
    lbu     a4, 0(a4)
    /* Blink hide (bit 10) masked by s1 (-1 if blink_hide else 0). */
    slli    a5, t0, 21
    srai    a5, a5, 31
    and     a5, a5, s1
    not     a5, a5
    and     a4, a4, a5
    /* Underline (bit 9) masked by s0 (-1 if underline_row else 0). */
    slli    a5, t0, 22
    srai    a5, a5, 31
    and     a5, a5, s0
    or      a4, a4, a5
    /* Invert (bit 8). */
    slli    a5, t0, 23
    srai    a5, a5, 31
    xor     a4, a4, a5
    RV_EMIT_GLYPH \idx
    .endm

    .global ntsc_render_text2b_asm
    .type ntsc_render_text2b_asm, @function
ntsc_render_text2b_asm:
    slli    t2, a3, 16
    srli    t2, t2, 16              /* cols */
    beqz    t2, .Ltxt2b_ret_now
    la      t1, ntsc_nibble_lut
    srli    a3, a3, 16              /* bit 0 = underline_row, bit 1 = blink_hide */

    andi    a4, a1, 1
    bnez    a4, .Ltxt2b_unaligned_entry

    /* Path 1: flags == 0 (invert only, rows 0..6 when blink visible). */
    bnez    a3, .Ltxt2b_check_ul
    srli    t0, t2, 1
    beqz    t0, .Ltxt2b_inv_tail
    slli    t0, t0, 2
    add     a3, a1, t0
    andi    t2, t2, 1
.Ltxt2b_inv_loop2:
    RV_TEXT2B_INV_CELL 0
    RV_TEXT2B_INV_CELL 1
    addi    a1, a1, 4
    addi    a0, a0, 16
    bne     a1, a3, .Ltxt2b_inv_loop2
    beqz    t2, .Ltxt2b_ret_now
.Ltxt2b_inv_tail:
    RV_TEXT2B_INV_CELL 0
.Ltxt2b_ret_now:
    ret

    /* Path 2: flags == 1 (underline_row = 1, blink_hide = 0). */
.Ltxt2b_check_ul:
    li      t0, 1
    bne     a3, t0, .Ltxt2b_full_entry
    srli    t0, t2, 1
    beqz    t0, .Ltxt2b_ul_tail
    slli    t0, t0, 2
    add     a3, a1, t0
    andi    t2, t2, 1
.Ltxt2b_ul_loop2:
    RV_TEXT2B_UL_CELL 0
    RV_TEXT2B_UL_CELL 1
    addi    a1, a1, 4
    addi    a0, a0, 16
    bne     a1, a3, .Ltxt2b_ul_loop2
    beqz    t2, .Ltxt2b_ret_now
.Ltxt2b_ul_tail:
    RV_TEXT2B_UL_CELL 0
    ret

    /* Path 3: blink_hide active (with or without underline_row). */
.Ltxt2b_full_entry:
    addi    sp, sp, -8
    sw      s0, 0(sp)
    sw      s1, 4(sp)
    andi    s0, a3, 1
    neg     s0, s0                  /* -1 if underline_row else 0 */
    srli    s1, a3, 1
    andi    s1, s1, 1
    neg     s1, s1                  /* -1 if blink_hide else 0 */

    srli    t0, t2, 1
    beqz    t0, .Ltxt2b_full_tail
    slli    t0, t0, 2
    add     a3, a1, t0
    andi    t2, t2, 1
.Ltxt2b_full_loop2:
    RV_TEXT2B_FULL_CELL 0
    RV_TEXT2B_FULL_CELL 1
    addi    a1, a1, 4
    addi    a0, a0, 16
    bne     a1, a3, .Ltxt2b_full_loop2
    beqz    t2, .Ltxt2b_full_done
.Ltxt2b_full_tail:
    RV_TEXT2B_FULL_CELL 0
    j       .Ltxt2b_full_done

.Ltxt2b_unaligned_entry:
    addi    sp, sp, -8
    sw      s0, 0(sp)
    sw      s1, 4(sp)
    andi    s0, a3, 1
    neg     s0, s0
    srli    s1, a3, 1
    andi    s1, s1, 1
    neg     s1, s1
    slli    t2, t2, 1
    add     a3, a1, t2
.Ltxt2b_unaligned_loop:
    lbu     a4, 0(a1)
    lbu     t0, 1(a1)
    slli    t0, t0, 8
    andi    a4, a4, 0x7F
    add     a4, a2, a4
    lbu     a4, 0(a4)
    slli    a5, t0, 21
    srai    a5, a5, 31
    and     a5, a5, s1
    not     a5, a5
    and     a4, a4, a5
    slli    a5, t0, 22
    srai    a5, a5, 31
    and     a5, a5, s0
    or      a4, a4, a5
    slli    a5, t0, 23
    srai    a5, a5, 31
    xor     a4, a4, a5
    RV_EMIT_GLYPH 0
    addi    a1, a1, 2
    addi    a0, a0, 8
    bne     a1, a3, .Ltxt2b_unaligned_loop

.Ltxt2b_full_done:
    lw      s0, 0(sp)
    lw      s1, 4(sp)
    addi    sp, sp, 8
    ret
    .size ntsc_render_text2b_asm, . - ntsc_render_text2b_asm


/* =========================================================================
 * void ntsc_pwm_feed_rv32ec(const uint8_t *src, volatile uint16_t *ccr,
 *                           uint32_t count)
 *   DMA-less fallback: streams duty bytes to TIM1->CCR at 8 cycles/pixel.
 * ========================================================================= */
    .global ntsc_pwm_feed_rv32ec
    .type ntsc_pwm_feed_rv32ec, @function
ntsc_pwm_feed_rv32ec:
    beqz    a2, .Lfeed_done
.Lfeed_loop:
    lbu     a3, 0(a0)               /* 2 cycles */
    sh      a3, 0(a1)               /* 2 cycles */
    addi    a0, a0, 1               /* 1 cycle  */
    addi    a2, a2, -1              /* 1 cycle  */
    bnez    a2, .Lfeed_loop         /* 2 cycles taken -> 8 cycles/pixel */
.Lfeed_done:
    ret
    .size ntsc_pwm_feed_rv32ec, . - ntsc_pwm_feed_rv32ec

    .option pop
