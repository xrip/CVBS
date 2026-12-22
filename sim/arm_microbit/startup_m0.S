    .syntax unified
    .cpu cortex-m0
    .thumb

    .section .vectors, "a", %progbits
    .global _vectors
_vectors:
    .word _estack
    .word Reset_Handler
    .word Default_Handler
    .word Default_Handler

    .section .text.Reset_Handler, "ax", %progbits
    .global Reset_Handler
    .thumb_func
Reset_Handler:
    /* Copy .data from Flash to SRAM. */
    ldr r0, =_sdata
    ldr r1, =_edata
    ldr r2, =_sidata
1:
    cmp r0, r1
    bhs 2f
    ldr r3, [r2]
    str r3, [r0]
    adds r0, r0, #4
    adds r2, r2, #4
    b 1b
2:
    /* Zero .bss in SRAM. */
    ldr r0, =_sbss
    ldr r1, =_ebss
    movs r2, #0
3:
    cmp r0, r1
    bhs 4f
    str r2, [r0]
    adds r0, r0, #4
    b 3b
4:
    bl main
5:
    b 5b

    .section .text.Default_Handler, "ax", %progbits
    .thumb_func
Default_Handler:
    b Default_Handler
