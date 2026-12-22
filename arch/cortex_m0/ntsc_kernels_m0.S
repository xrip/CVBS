/*
 * Hand-tuned ARM Cortex-M0 / M0+ (PY32F003, ARMv6-M Thumb-1) scanline kernels.
 * Uses ldmia/stmia bursts, low-register allocation, and branchless attributes.
 */

    .syntax unified
    .cpu cortex-m0
    .thumb

    .section .text.ntsc_kernels_m0, "ax", %progbits

/* =========================================================================
 * void ntsc_expand_1bpp_asm(uint8_t *dst, const uint8_t *src,
 *                           uint32_t width_bytes, const uint32_t *lut)
 *   r0 = dst (4-byte aligned), r1 = src, r2 = width_bytes, r3 = lut (64 B)
 * ========================================================================= */
    .global ntsc_expand_1bpp_asm
    .thumb_func
    .type ntsc_expand_1bpp_asm, %function
ntsc_expand_1bpp_asm:
    cmp     r2, #0
    beq     .Lm0_1bpp_ret
    push    {r4, r5, r6, r7, lr}
    movs    r6, #0x3C               /* nibble * 4 mask */

    /* Use 32-bit word loads when src is 4-byte aligned and width >= 4. */
    lsls    r4, r1, #30
    bne     .Lm0_1bpp_byte_setup
    lsrs    r4, r2, #2
    beq     .Lm0_1bpp_byte_setup
    lsls    r4, r4, #2
    adds    r4, r1, r4
    mov     ip, r4                  /* ip = src_end4 */
    lsls    r2, r2, #30
    lsrs    r2, r2, #30             /* remaining tail bytes (0..3) */
    mov     lr, r2                  /* save tail count in lr */

.Lm0_1bpp_word_loop:
    ldmia   r1!, {r2}               /* 4 source bytes = 32 pixels in 2 cycles */

    /* Byte 0 hi/lo + Byte 1 hi -> burst store 12 bytes */
    lsrs    r4, r2, #2
    ands    r4, r6
    ldr     r4, [r3, r4]
    lsls    r5, r2, #2
    ands    r5, r6
    ldr     r5, [r3, r5]
    lsrs    r7, r2, #10
    ands    r7, r6
    ldr     r7, [r3, r7]
    stmia   r0!, {r4, r5, r7}

    /* Byte 1 lo + Byte 2 hi/lo -> burst store 12 bytes */
    lsrs    r4, r2, #6
    ands    r4, r6
    ldr     r4, [r3, r4]
    lsrs    r5, r2, #18
    ands    r5, r6
    ldr     r5, [r3, r5]
    lsrs    r7, r2, #14
    ands    r7, r6
    ldr     r7, [r3, r7]
    stmia   r0!, {r4, r5, r7}

    /* Byte 3 hi/lo -> burst store 8 bytes */
    lsrs    r4, r2, #28
    lsls    r4, r4, #2
    ldr     r4, [r3, r4]
    lsrs    r5, r2, #22
    ands    r5, r6
    ldr     r5, [r3, r5]
    stmia   r0!, {r4, r5}

    cmp     r1, ip
    bne     .Lm0_1bpp_word_loop

    mov     r2, lr
    cmp     r2, #0
    beq     .Lm0_1bpp_pop

.Lm0_1bpp_byte_setup:
    adds    r2, r1, r2
    mov     ip, r2
.Lm0_1bpp_byte_loop:
    ldrb    r2, [r1, #0]
    adds    r1, r1, #1
    lsrs    r4, r2, #2
    ands    r4, r6
    ldr     r4, [r3, r4]
    lsls    r5, r2, #2
    ands    r5, r6
    ldr     r5, [r3, r5]
    stmia   r0!, {r4, r5}
    cmp     r1, ip
    bne     .Lm0_1bpp_byte_loop

.Lm0_1bpp_pop:
    pop     {r4, r5, r6, r7, pc}
.Lm0_1bpp_ret:
    bx      lr
    .size ntsc_expand_1bpp_asm, . - ntsc_expand_1bpp_asm


/* =========================================================================
 * void ntsc_render_text1b_asm(uint8_t *dst, const uint8_t *row_cells,
 *                             const uint8_t *font_row, uint32_t cols)
 *   r0 = dst, r1 = row_cells, r2 = font_row, r3 = cols
 * ========================================================================= */
    .macro M0_TEXT1B_FROM_LOWBYTE
    lsls    r5, r7, #25
    lsrs    r5, r5, #25             /* char index 0..127 */
    ldrb    r5, [r2, r5]            /* glyph byte */
    lsls    r4, r7, #24
    asrs    r4, r4, #31             /* bit 7 -> 0 or -1 invert mask */
    eors    r5, r4
    lsrs    r4, r5, #2
    ands    r4, r6
    ldr     r4, [r3, r4]
    lsls    r5, r5, #2
    ands    r5, r6
    ldr     r5, [r3, r5]
    stmia   r0!, {r4, r5}
    .endm

    .global ntsc_render_text1b_asm
    .thumb_func
    .type ntsc_render_text1b_asm, %function
ntsc_render_text1b_asm:
    cmp     r3, #0
    beq     .Lm0_t1b_ret
    push    {r4, r5, r6, r7, lr}
    mov     lr, r3                  /* save cols */
    ldr     r3, =ntsc_nibble_lut
    movs    r6, #0x3C

    /* Word-load 4 chars at once when row_cells is 4-byte aligned and cols >= 4. */
    lsls    r4, r1, #30
    bne     .Lm0_t1b_byte_setup
    mov     r4, lr
    lsrs    r5, r4, #2
    beq     .Lm0_t1b_byte_setup
    lsls    r5, r5, #2
    adds    r5, r1, r5
    mov     ip, r5                  /* ip = end of 4-char blocks */
    lsls    r4, r4, #30
    lsrs    r4, r4, #30
    mov     lr, r4                  /* tail cols (0..3) */

.Lm0_t1b_loop4:
    ldmia   r1!, {r7}               /* load 4 characters in 2 cycles */
    M0_TEXT1B_FROM_LOWBYTE
    lsrs    r7, r7, #8
    M0_TEXT1B_FROM_LOWBYTE
    lsrs    r7, r7, #8
    M0_TEXT1B_FROM_LOWBYTE
    lsrs    r7, r7, #8
    M0_TEXT1B_FROM_LOWBYTE
    cmp     r1, ip
    bne     .Lm0_t1b_loop4

    mov     r4, lr
    cmp     r4, #0
    beq     .Lm0_t1b_pop

.Lm0_t1b_byte_setup:
    mov     r4, lr
    adds    r4, r1, r4
    mov     ip, r4
.Lm0_t1b_byte_loop:
    ldrb    r7, [r1, #0]
    adds    r1, r1, #1
    M0_TEXT1B_FROM_LOWBYTE
    cmp     r1, ip
    bne     .Lm0_t1b_byte_loop

.Lm0_t1b_pop:
    pop     {r4, r5, r6, r7, pc}
.Lm0_t1b_ret:
    bx      lr
    .size ntsc_render_text1b_asm, . - ntsc_render_text1b_asm


/* =========================================================================
 * void ntsc_render_text2b_asm(uint8_t *dst, const uint8_t *row_cells,
 *                             const uint8_t *font_row, uint32_t cols_and_flags)
 *   r0 = dst, r1 = row_cells, r2 = font_row, r3 = cols | (flags << 16)
 * ========================================================================= */
    .macro M0_EMIT_GLYPH
    lsrs    r4, r5, #2
    ands    r4, r6
    ldr     r4, [r3, r4]
    lsls    r5, r5, #2
    ands    r5, r6
    ldr     r5, [r3, r5]
    stmia   r0!, {r4, r5}
    .endm

    /* Process low 16 bits of r7: [6:0]=char, [8]=invert. */
    .macro M0_T2B_INV_LOWHALF
    lsls    r5, r7, #25
    lsrs    r5, r5, #25
    ldrb    r5, [r2, r5]
    lsls    r4, r7, #23
    asrs    r4, r4, #31
    eors    r5, r4
    M0_EMIT_GLYPH
    .endm

    /* Process low 16 bits of r7: [6:0]=char, [9]=underline, [8]=invert. */
    .macro M0_T2B_UL_LOWHALF
    lsls    r5, r7, #25
    lsrs    r5, r5, #25
    ldrb    r5, [r2, r5]
    lsls    r4, r7, #22
    asrs    r4, r4, #31
    orrs    r5, r4
    lsls    r4, r7, #23
    asrs    r4, r4, #31
    eors    r5, r4
    M0_EMIT_GLYPH
    .endm

    /* Process low 16 bits of r7: blink_hide (bit 10) + optional underline (bit 9) + invert (bit 8). */
    .macro M0_T2B_BLINK_LOWHALF do_ul
    lsls    r5, r7, #25
    lsrs    r5, r5, #25
    ldrb    r5, [r2, r5]
    lsls    r4, r7, #21
    asrs    r4, r4, #31             /* -1 if blink set */
    bics    r5, r4                  /* glyph = 0 if blink set */
    .if \do_ul
    lsls    r4, r7, #22
    asrs    r4, r4, #31
    orrs    r5, r4
    .endif
    lsls    r4, r7, #23
    asrs    r4, r4, #31
    eors    r5, r4
    M0_EMIT_GLYPH
    .endm

    .global ntsc_render_text2b_asm
    .thumb_func
    .type ntsc_render_text2b_asm, %function
ntsc_render_text2b_asm:
    push    {r4, r5, r6, r7, lr}
    lsls    r4, r3, #16
    bne     1f
    pop     {r4, r5, r6, r7, pc}
1:
    lsrs    r4, r4, #16             /* r4 = cols */
    lsrs    r5, r3, #16             /* r5 = flags (bit0=ul, bit1=blink_hide) */
    ldr     r3, =ntsc_nibble_lut
    movs    r6, #0x3C

    /* Check 4-byte alignment of row_cells for 2-cell word loads. */
    lsls    r7, r1, #30
    beq     2f
    b       .Lm0_t2b_unaligned
2:

    /* Compute end pointer for pairs (4 bytes per 2 cells). */
    lsrs    r7, r4, #1
    lsls    r7, r7, #2
    adds    r7, r1, r7
    mov     ip, r7
    lsls    r4, r4, #31
    lsrs    r4, r4, #31             /* tail cell (0 or 1) */
    mov     lr, r4

    cmp     r5, #0
    bne     3f
    b       .Lm0_t2b_inv_entry
3:
    cmp     r5, #1
    bne     4f
    b       .Lm0_t2b_ul_entry
4:
    cmp     r5, #2
    bne     5f
    b       .Lm0_t2b_blk_entry
5:
    b       .Lm0_t2b_blkul_entry

    /* --- Path 0: invert only (rows 0..6, blink visible) --- */
.Lm0_t2b_inv_entry:
    cmp     r1, ip
    beq     .Lm0_t2b_inv_tail
.Lm0_t2b_inv_loop2:
    ldmia   r1!, {r7}               /* 2 DOS cells in 2 cycles */
    M0_T2B_INV_LOWHALF
    lsrs    r7, r7, #16
    M0_T2B_INV_LOWHALF
    cmp     r1, ip
    bne     .Lm0_t2b_inv_loop2
.Lm0_t2b_inv_tail:
    mov     r4, lr
    cmp     r4, #0
    bne     6f
    pop     {r4, r5, r6, r7, pc}
6:
    ldrh    r7, [r1, #0]
    M0_T2B_INV_LOWHALF
    pop     {r4, r5, r6, r7, pc}

    /* --- Path 1: underline + invert (row 7, blink visible) --- */
.Lm0_t2b_ul_entry:
    cmp     r1, ip
    beq     .Lm0_t2b_ul_tail
.Lm0_t2b_ul_loop2:
    ldmia   r1!, {r7}
    M0_T2B_UL_LOWHALF
    lsrs    r7, r7, #16
    M0_T2B_UL_LOWHALF
    cmp     r1, ip
    bne     .Lm0_t2b_ul_loop2
.Lm0_t2b_ul_tail:
    mov     r4, lr
    cmp     r4, #0
    bne     7f
    pop     {r4, r5, r6, r7, pc}
7:
    ldrh    r7, [r1, #0]
    M0_T2B_UL_LOWHALF
    pop     {r4, r5, r6, r7, pc}

    /* --- Path 2: blink_hide + invert (rows 0..6, blink hidden) --- */
.Lm0_t2b_blk_entry:
    cmp     r1, ip
    beq     .Lm0_t2b_blk_tail
.Lm0_t2b_blk_loop2:
    ldmia   r1!, {r7}
    M0_T2B_BLINK_LOWHALF 0
    lsrs    r7, r7, #16
    M0_T2B_BLINK_LOWHALF 0
    cmp     r1, ip
    bne     .Lm0_t2b_blk_loop2
.Lm0_t2b_blk_tail:
    mov     r4, lr
    cmp     r4, #0
    bne     8f
    pop     {r4, r5, r6, r7, pc}
8:
    ldrh    r7, [r1, #0]
    M0_T2B_BLINK_LOWHALF 0
    pop     {r4, r5, r6, r7, pc}

    /* --- Path 3: blink_hide + underline + invert (row 7, blink hidden) --- */
.Lm0_t2b_blkul_entry:
    cmp     r1, ip
    beq     .Lm0_t2b_blkul_tail
.Lm0_t2b_blkul_loop2:
    ldmia   r1!, {r7}
    M0_T2B_BLINK_LOWHALF 1
    lsrs    r7, r7, #16
    M0_T2B_BLINK_LOWHALF 1
    cmp     r1, ip
    bne     .Lm0_t2b_blkul_loop2
.Lm0_t2b_blkul_tail:
    mov     r4, lr
    cmp     r4, #0
    bne     9f
    pop     {r4, r5, r6, r7, pc}
9:
    ldrh    r7, [r1, #0]
    M0_T2B_BLINK_LOWHALF 1
    pop     {r4, r5, r6, r7, pc}

    /* --- Fallback for non-4-byte-aligned row_cells --- */
.Lm0_t2b_unaligned:
    lsls    r4, r4, #1
    adds    r4, r1, r4
    mov     ip, r4
    mov     lr, r5                  /* save flags */
.Lm0_t2b_unaligned_loop:
    ldrb    r5, [r1, #0]
    ldrb    r7, [r1, #1]
    adds    r1, r1, #2
    lsls    r5, r5, #25
    lsrs    r5, r5, #25
    ldrb    r5, [r2, r5]
    mov     r4, lr
    lsrs    r4, r4, #2              /* carry = bit 1 (blink_hide) */
    bcc     1f
    lsls    r4, r7, #29             /* bit 2 (NTSC_ATTR_BLINK) -> sign */
    asrs    r4, r4, #31
    bics    r5, r4
1:
    mov     r4, lr
    lsrs    r4, r4, #1              /* carry = bit 0 (underline_row) */
    bcc     2f
    lsls    r4, r7, #30             /* bit 1 (NTSC_ATTR_UNDERLINE) -> sign */
    asrs    r4, r4, #31
    orrs    r5, r4
2:
    lsls    r4, r7, #31             /* bit 0 (NTSC_ATTR_INVERT) -> sign */
    asrs    r4, r4, #31
    eors    r5, r4
    M0_EMIT_GLYPH
    cmp     r1, ip
    bne     .Lm0_t2b_unaligned_loop

.Lm0_t2b_pop:
    pop     {r4, r5, r6, r7, pc}
.Lm0_t2b_ret:
    bx      lr
    .size ntsc_render_text2b_asm, . - ntsc_render_text2b_asm


/* =========================================================================
 * void ntsc_pwm_feed_m0(const uint8_t *src, volatile uint16_t *ccr,
 *                       uint32_t count)
 *   DMA-less fallback in 0-WS SRAM: streams duty bytes to TIM1->CCR.
 * ========================================================================= */
    .section .ramfunc.ntsc_pwm_feed_m0, "ax", %progbits
    .global ntsc_pwm_feed_m0
    .thumb_func
    .type ntsc_pwm_feed_m0, %function
ntsc_pwm_feed_m0:
    cmp     r2, #0
    beq     .Lm0_feed_done
.Lm0_feed_loop:
    ldrb    r3, [r0, #0]            /* 2 cycles */
    strh    r3, [r1, #0]            /* 2 cycles */
    adds    r0, r0, #1              /* 1 cycle  */
    subs    r2, r2, #1              /* 1 cycle  */
    bne     .Lm0_feed_loop          /* 2 cycles taken -> 8 cycles/pixel */
.Lm0_feed_done:
    bx      lr
    .size ntsc_pwm_feed_m0, . - ntsc_pwm_feed_m0
