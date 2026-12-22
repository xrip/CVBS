/*
 * Hand-tuned ARM Cortex-M0 / M0+ (PY32F003, ARMv6-M Thumb-1) 16-color VGA kernels.
 * Uses SWAR 4bpp unpacking, ldmia/stmia bursts, and zero stack spills in inner loops.
 */

    .syntax unified
    .cpu cortex-m0
    .thumb

    .section .text.vga_kernels_m0, "ax", %progbits

/* =========================================================================
 * void vga_expand_4bpp_asm(uint8_t *dst, const uint8_t *src, uint32_t width_bytes)
 *   r0 = dst (4-byte aligned), r1 = src, r2 = width_bytes (2 pixels/byte)
 * ========================================================================= */
    .macro M0_UNPACK_4PX out_reg, tmp_reg
    uxtb    \out_reg, r3            /* [0 : 0 : 0 : b0] */
    lsls    \tmp_reg, r3, #8
    ands    \tmp_reg, r7            /* [0 : b1 : 0 : 0] */
    orrs    \out_reg, \tmp_reg      /* [0 : b1 : 0 : b0] */
    lsrs    \tmp_reg, \out_reg, #4
    ands    \tmp_reg, r6            /* [0 : p2 : 0 : p0] */
    ands    \out_reg, r6
    lsls    \out_reg, \out_reg, #8  /* [p3 : 0 : p1 : 0] */
    orrs    \out_reg, \tmp_reg      /* [p3 : p2 : p1 : p0] */
    .endm

    .global vga_expand_4bpp_asm
    .thumb_func
    .type vga_expand_4bpp_asm, %function
vga_expand_4bpp_asm:
    cmp     r2, #0
    beq     .Lm0_v4_ret
    push    {r4, r5, r6, r7, lr}

    /* Use 2x-unrolled SWAR (8 bytes = 16 pixels) when aligned and width >= 8. */
    lsls    r4, r1, #30
    bne     .Lm0_v4_byte_setup
    lsrs    r4, r2, #2
    beq     .Lm0_v4_byte_setup

    ldr     r6, =0x000F000F
    ldr     r7, =0x00FF0000
    mov     lr, r2

    lsrs    r4, r2, #3
    beq     .Lm0_v4_word1_check
    lsls    r4, r4, #3
    adds    r4, r1, r4
    mov     ip, r4
    lsls    r2, r2, #29
    lsrs    r2, r2, #29             /* tail bytes (0..7) */
    mov     lr, r2

.Lm0_v4_word2_loop:
    ldmia   r1!, {r3}
    M0_UNPACK_4PX r4, r5
    lsrs    r3, r3, #16
    M0_UNPACK_4PX r5, r2
    stmia   r0!, {r4, r5}
    ldmia   r1!, {r3}
    M0_UNPACK_4PX r4, r5
    lsrs    r3, r3, #16
    M0_UNPACK_4PX r5, r2
    stmia   r0!, {r4, r5}
    cmp     r1, ip
    bne     .Lm0_v4_word2_loop

    mov     r2, lr
.Lm0_v4_word1_check:
    lsrs    r4, r2, #2
    beq     .Lm0_v4_tail_check
    ldmia   r1!, {r3}
    M0_UNPACK_4PX r4, r5
    lsrs    r3, r3, #16
    M0_UNPACK_4PX r5, r2
    stmia   r0!, {r4, r5}
    mov     r2, lr
    lsls    r2, r2, #30
    lsrs    r2, r2, #30
.Lm0_v4_tail_check:
    cmp     r2, #0
    beq     .Lm0_v4_pop

.Lm0_v4_byte_setup:
    adds    r2, r1, r2
    mov     ip, r2
    movs    r6, #0x0F
.Lm0_v4_byte_loop:
    ldrb    r3, [r1, #0]
    adds    r1, r1, #1
    lsrs    r4, r3, #4
    ands    r3, r6
    strb    r4, [r0, #0]
    strb    r3, [r0, #1]
    adds    r0, r0, #2
    cmp     r1, ip
    bne     .Lm0_v4_byte_loop

.Lm0_v4_pop:
    pop     {r4, r5, r6, r7, pc}
.Lm0_v4_ret:
    bx      lr
    .size vga_expand_4bpp_asm, . - vga_expand_4bpp_asm


/* =========================================================================
 * void vga_render_text16_asm(uint8_t *dst, const uint8_t *row_cells,
 *                            const uint8_t *font_row, uint32_t cols)
 *   r0 = dst, r1 = row_cells, r2 = font_row, r3 = cols
 *   r3 = mask_lut, r8 = splat_lut, r9 = bg4, r10 = saved_word, ip = end
 * ========================================================================= */
    .macro M0_VGA_TEXT16_LOWHALF
    lsrs    r4, r7, #6
    ands    r4, r6                  /* (fg) * 4 */
    add     r4, r8
    ldr     r4, [r4, #0]            /* fg4 */
    lsrs    r5, r7, #10
    ands    r5, r6                  /* (bg) * 4 */
    add     r5, r8
    ldr     r5, [r5, #0]            /* bg4 */
    eors    r4, r5                  /* diff4 = fg4 ^ bg4 */
    mov     r9, r5                  /* save bg4 in r9 */
    lsls    r5, r7, #25
    lsrs    r5, r5, #25             /* ch (0..127) */
    ldrb    r5, [r2, r5]            /* glyph */
    mov     r7, r4                  /* r7 = diff4 */
    lsrs    r4, r5, #2
    ands    r4, r6
    ldr     r4, [r3, r4]
    ands    r4, r7                  /* mask_hi & diff4 */
    lsls    r5, r5, #2
    ands    r5, r6
    ldr     r5, [r3, r5]
    ands    r5, r7                  /* mask_lo & diff4 */
    mov     r7, r9                  /* bg4 */
    eors    r4, r7
    eors    r5, r7
    stmia   r0!, {r4, r5}
    .endm

    .global vga_render_text16_asm
    .thumb_func
    .type vga_render_text16_asm, %function
vga_render_text16_asm:
    cmp     r3, #0
    bne     1f
    bx      lr
1:
    push    {r4, r5, r6, r7, lr}
    mov     r4, r8
    mov     r5, r9
    mov     r6, r10
    push    {r4, r5, r6}

    mov     r4, r3                  /* cols */
    ldr     r3, =vga_nibble_mask_lut
    ldr     r5, =vga_color_splat_lut
    mov     r8, r5
    movs    r6, #0x3C

    /* Use 2-cell word loads when row_cells is 4-byte aligned and cols >= 2. */
    lsls    r7, r1, #30
    bne     .Lm0_vt16_unaligned
    lsrs    r7, r4, #1
    beq     .Lm0_vt16_unaligned
    lsls    r7, r7, #2
    adds    r7, r1, r7
    mov     ip, r7
    lsls    r4, r4, #31
    lsrs    r4, r4, #31
    mov     lr, r4                  /* tail cell (0 or 1) */

.Lm0_vt16_loop2:
    ldmia   r1!, {r7}               /* 2 DOS 16-color cells in 2 cycles */
    mov     r10, r7
    M0_VGA_TEXT16_LOWHALF
    mov     r7, r10
    lsrs    r7, r7, #16
    M0_VGA_TEXT16_LOWHALF
    cmp     r1, ip
    bne     .Lm0_vt16_loop2

    mov     r4, lr
    cmp     r4, #0
    beq     .Lm0_vt16_pop
    ldrh    r7, [r1, #0]
    M0_VGA_TEXT16_LOWHALF
    b       .Lm0_vt16_pop

.Lm0_vt16_unaligned:
    lsls    r4, r4, #1
    adds    r4, r1, r4
    mov     ip, r4
.Lm0_vt16_unaligned_loop:
    ldrb    r5, [r1, #0]
    ldrb    r7, [r1, #1]
    adds    r1, r1, #2
    lsls    r7, r7, #8
    orrs    r7, r5
    M0_VGA_TEXT16_LOWHALF
    cmp     r1, ip
    bne     .Lm0_vt16_unaligned_loop

.Lm0_vt16_pop:
    pop     {r4, r5, r6}
    mov     r8, r4
    mov     r9, r5
    mov     r10, r6
    pop     {r4, r5, r6, r7, pc}
.Lm0_vt16_ret:
    bx      lr
    .size vga_render_text16_asm, . - vga_render_text16_asm


/* =========================================================================
 * void vga_expand_1bpp_asm(uint8_t *dst, const uint8_t *src,
 *                          uint32_t width_bytes, uint32_t fg_bg_attr)
 *   r0 = dst, r1 = src, r2 = width_bytes, r3 = (bg << 4) | fg
 *   Keeps r6 = bg4 and r7 = diff4 in low registers (no high-register swaps).
 * ========================================================================= */
    .macro M0_VGA_1BPP_BYTE is_last
    lsls    r5, r2, #28
    lsrs    r5, r5, #26             /* (lo_nibble) * 4 */
    .if \is_last
    lsrs    r4, r2, #4
    lsls    r4, r4, #2              /* upper bits of r2 are already 0 */
    .else
    lsrs    r2, r2, #4
    lsls    r4, r2, #28
    lsrs    r4, r4, #26             /* (hi_nibble) * 4 */
    lsrs    r2, r2, #4
    .endif
    ldr     r4, [r3, r4]
    ands    r4, r7
    eors    r4, r6
    ldr     r5, [r3, r5]
    ands    r5, r7
    eors    r5, r6
    stmia   r0!, {r4, r5}
    .endm

    .global vga_expand_1bpp_asm
    .thumb_func
    .type vga_expand_1bpp_asm, %function
vga_expand_1bpp_asm:
    cmp     r2, #0
    beq     .Lm0_v1_ret
    push    {r4, r5, r6, r7, lr}

    movs    r6, #0x3C
    ldr     r5, =vga_color_splat_lut
    lsls    r4, r3, #2
    ands    r4, r6
    ldr     r4, [r5, r4]            /* fg4 */
    lsrs    r7, r3, #2
    ands    r7, r6
    ldr     r6, [r5, r7]            /* r6 = bg4 */
    movs    r7, r4
    eors    r7, r6                  /* r7 = diff4 = fg4 ^ bg4 */
    ldr     r3, =vga_nibble_mask_lut

    lsls    r4, r1, #30
    bne     .Lm0_v1_byte_setup
    lsrs    r4, r2, #2
    beq     .Lm0_v1_byte_setup
    lsls    r4, r4, #2
    adds    r4, r1, r4
    mov     ip, r4
    lsls    r2, r2, #30
    lsrs    r2, r2, #30
    mov     lr, r2

.Lm0_v1_word_loop:
    ldmia   r1!, {r2}               /* 4 bytes = 32 pixels */
    M0_VGA_1BPP_BYTE 0
    M0_VGA_1BPP_BYTE 0
    M0_VGA_1BPP_BYTE 0
    M0_VGA_1BPP_BYTE 1
    cmp     r1, ip
    bne     .Lm0_v1_word_loop

    mov     r2, lr
    cmp     r2, #0
    beq     .Lm0_v1_pop

.Lm0_v1_byte_setup:
    adds    r2, r1, r2
    mov     ip, r2
.Lm0_v1_byte_loop:
    ldrb    r2, [r1, #0]
    adds    r1, r1, #1
    M0_VGA_1BPP_BYTE 1
    cmp     r1, ip
    bne     .Lm0_v1_byte_loop

.Lm0_v1_pop:
    pop     {r4, r5, r6, r7, pc}
.Lm0_v1_ret:
    bx      lr
    .size vga_expand_1bpp_asm, . - vga_expand_1bpp_asm
