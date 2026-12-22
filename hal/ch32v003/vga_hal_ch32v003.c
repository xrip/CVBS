#include "vga_hal_ch32v003.h"
#include "ch32v003_regs.h"

#define VGA_LINE_TICKS         VGA_US_X100_TO_TICKS(VGA_SYSCLK_HZ, VGA_LINE_US_X100)
#define VGA_HSYNC_TICKS        VGA_US_X100_TO_TICKS(VGA_SYSCLK_HZ, VGA_HSYNC_US_X100)
#define VGA_ACTIVE_START_TICKS VGA_US_X100_TO_TICKS(VGA_SYSCLK_HZ, VGA_ACTIVE_START_US_X100)

static vga_video_t *g_vga_hal = 0;

static void clock_init_48mhz(void) {
    CH32_FLASH->ACTLR = 1u;
    CH32_RCC->CTLR |= (1u << 24);
    while ((CH32_RCC->CTLR & (1u << 25)) == 0u) {
    }
    CH32_RCC->CFGR0 = (CH32_RCC->CFGR0 & ~0x000000F3u) | 0x00000002u;
    while (((CH32_RCC->CFGR0 >> 2) & 3u) != 2u) {
    }
}

void vga_hal_ch32v003_init(vga_video_t *video) {
    g_vga_hal = video;
    clock_init_48mhz();

    CH32_RCC->AHBPCENR |= CH32_RCC_AHB_DMA1;
    CH32_RCC->APB2PCENR |= CH32_RCC_APB2_AFIO | CH32_RCC_APB2_GPIOC
                         | CH32_RCC_APB2_GPIOD | CH32_RCC_APB2_TIM1;
    CH32_RCC->APB1PCENR |= CH32_RCC_APB1_TIM2;

    /* PC0..PC3: 50 MHz push-pull outputs (0x3 per pin) for 4-bit RGBI. */
    CH32_GPIOC->OUTDR = 0u;
    CH32_GPIOC->CFGLR = (CH32_GPIOC->CFGLR & ~0x0000FFFFu) | 0x00003333u;

    /* PD3: VSYNC GPIO push-pull 50 MHz (idle HIGH). PD4: TIM2_CH1 AF push-pull (0xB). */
    CH32_GPIOD->BSHR = (1u << 3);
    CH32_GPIOD->CFGLR = (CH32_GPIOD->CFGLR & ~(0xFFu << 12)) | (0xB3u << 12);

    /* TIM1 triggers DMA1 Ch5 at the pixel clock (ARR=5 -> 8 MHz @ 48 MHz). */
    CH32_TIM1->CTLR1 = 0u;
    CH32_TIM1->PSC = 0u;
    CH32_TIM1->ATRLR = VGA_PIXEL_ARR;
    CH32_TIM1->RPTCR = 0u;
    CH32_TIM1->SWEVGR = 1u;
    CH32_TIM1->DMAINTENR = (1u << 8);   /* UDE */

    /* Configure DMA1 Ch5: 8-bit SRAM scanline -> 16-bit GPIOC->OUTDR. */
    ch32_dma_ch_t *ch5 = &CH32_DMA1->CH[4];
    ch5->CFGR = 0u;
    ch5->PADDR = (uint32_t)&CH32_GPIOC->OUTDR;
    ch5->CFGR = (1u << 4) | (1u << 7) | (1u << 8) | (3u << 12);

    /* TIM2 generates hardware HSYNC on PD4 (PWM Mode 2: LOW while CNT < CCR1). */
    CH32_TIM2->CTLR1 = (1u << 7);       /* ARPE */
    CH32_TIM2->PSC = 0u;
    CH32_TIM2->ATRLR = (uint16_t)(VGA_LINE_TICKS - 1u);
    CH32_TIM2->CH1CVR = VGA_HSYNC_TICKS;
    CH32_TIM2->CH2CVR = VGA_ACTIVE_START_TICKS;
    CH32_TIM2->CHCTLR1 = (7u << 4) | (1u << 3); /* OC1M=111 (PWM2), OC1PE=1 */
    CH32_TIM2->CCER = 1u;               /* CC1E */
    CH32_TIM2->SWEVGR = 1u;
    CH32_TIM2->INTFR = 0u;
    /* One interrupt per VGA line at active video start (CC2). */
    CH32_TIM2->DMAINTENR = (1u << 2);

    CH32_PFIC_IENR2 = CH32_TIM2_IRQ_BIT;
}

void vga_hal_ch32v003_start(void) {
    CH32_TIM1->CTLR1 = (1u << 7) | 1u;
    CH32_TIM2->CTLR1 |= 1u;
}

void vga_hal_ch32v003_stop(void) {
    CH32_TIM2->CTLR1 &= ~1u;
    CH32_DMA1->CH[4].CFGR &= ~1u;
    CH32_GPIOC->OUTDR = 0u;
    CH32_GPIOD->BSHR = (1u << 3);
}

void vga_hal_ch32v003_tim2_isr(void) {
    CH32_TIM2->INTFR = ~(1u << 2);

    const uint8_t *dma_buf = 0;
    vga_line_kind_t kind = vga_begin_line(g_vga_hal, &dma_buf);
    if (kind == VGA_LINE_ACTIVE && dma_buf != 0) {
        ch32_dma_ch_t *ch5 = &CH32_DMA1->CH[4];
        ch5->CFGR &= ~1u;
        ch5->MADDR = (uint32_t)dma_buf;
        ch5->CNTR = VGA_LINE_BUF_SIZE;
        ch5->CFGR |= 1u;
    }

    if (vga_is_vsync_line(g_vga_hal->current_line)) {
        CH32_GPIOD->BCR = (1u << 3);    /* VSYNC active LOW */
    } else {
        CH32_GPIOD->BSHR = (1u << 3);   /* VSYNC idle HIGH */
    }

    vga_finish_line(g_vga_hal);
}
