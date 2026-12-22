/* OpenLCR-P1 C firmware hardware access and register definitions.
 * Targets the N32G032 register layout used by stock v1.2.0 and verified by
 * early bring-up shell definitions.
 */
#ifndef OPENLCR_C_REGS_H
#define OPENLCR_C_REGS_H

#include "lcrp1_board.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define REG16(addr) (*(volatile uint16_t *)(uintptr_t)(addr))

/* -------------------------------------------------------------------------- */
/* RCC                                                                        */
/* -------------------------------------------------------------------------- */
#define RCC_CTRL              REG32(LCR_RCC_BASE + 0x00UL)
#define RCC_CFG               REG32(LCR_RCC_BASE + 0x04UL)
#define RCC_AHBENR            REG32(LCR_RCC_BASE + 0x14UL)
#define RCC_APB2ENR           REG32(LCR_RCC_BASE + 0x18UL)
#define RCC_APB1ENR           REG32(LCR_RCC_BASE + 0x1CUL)
#define RCC_ADC_CFG           REG32(LCR_RCC_BASE + 0x2CUL)

#define RCC_BUS_MASK          0x00003ff3UL
#define RCC_APB2_MASK         0x0000009dUL /* AFIO|GPIOA/B/C/F */
#define RCC_APB2_AFIO         (1UL << 0)
#define RCC_APB2_GPIOA        (1UL << 2)
#define RCC_APB2_GPIOB        (1UL << 3)
#define RCC_APB2_GPIOC        (1UL << 4)
#define RCC_APB2_GPIOF        (1UL << 7)
#define RCC_APB2_USART1       (1UL << 14)
#define RCC_APB1_TIM4         (1UL << 2)
#define RCC_APB1_TIM6         (1UL << 4)
#define RCC_APB2_TIM8         (1UL << 13)

/* -------------------------------------------------------------------------- */
/* GPIO                                                                       */
/* -------------------------------------------------------------------------- */
#define GPIO_MODER_OFF        0x00UL
#define GPIO_OTYPER_OFF       0x04UL
#define GPIO_OSPEEDR_OFF      0x08UL
#define GPIO_PUPDR_OFF        0x0CUL
#define GPIO_IDR_OFF          0x10UL
#define GPIO_ODR_OFF          0x14UL
#define GPIO_BSRR_OFF         0x18UL
#define GPIO_AFRL_OFF         0x20UL
#define GPIO_AFRH_OFF         0x24UL
#define GPIO_BRR_OFF          0x28UL

#define GPIOA_MODER           REG32(LCR_GPIOA_BASE + GPIO_MODER_OFF)
#define GPIOA_OTYPER          REG32(LCR_GPIOA_BASE + GPIO_OTYPER_OFF)
#define GPIOA_PUPDR           REG32(LCR_GPIOA_BASE + GPIO_PUPDR_OFF)
#define GPIOA_IDR             REG32(LCR_GPIOA_BASE + GPIO_IDR_OFF)
#define GPIOA_ODR             REG32(LCR_GPIOA_BASE + GPIO_ODR_OFF)
#define GPIOA_BSRR            REG32(LCR_GPIOA_BASE + GPIO_BSRR_OFF)
#define GPIOA_AFRH            REG32(LCR_GPIOA_BASE + GPIO_AFRH_OFF)
#define GPIOA_BRR             REG32(LCR_GPIOA_BASE + GPIO_BRR_OFF)

#define GPIOB_MODER           REG32(LCR_GPIOB_BASE + GPIO_MODER_OFF)
#define GPIOB_OTYPER          REG32(LCR_GPIOB_BASE + GPIO_OTYPER_OFF)
#define GPIOB_PUPDR           REG32(LCR_GPIOB_BASE + GPIO_PUPDR_OFF)
#define GPIOB_IDR             REG32(LCR_GPIOB_BASE + GPIO_IDR_OFF)
#define GPIOB_ODR             REG32(LCR_GPIOB_BASE + GPIO_ODR_OFF)
#define GPIOB_BSRR            REG32(LCR_GPIOB_BASE + GPIO_BSRR_OFF)
#define GPIOB_BRR             REG32(LCR_GPIOB_BASE + GPIO_BRR_OFF)
#define GPIOB_AFRL            REG32(LCR_GPIOB_BASE + GPIO_AFRL_OFF)
#define GPIOB_AFRH            REG32(LCR_GPIOB_BASE + GPIO_AFRH_OFF)

#define GPIOC_MODER           REG32(LCR_GPIOC_BASE + GPIO_MODER_OFF)
#define GPIOC_OTYPER          REG32(LCR_GPIOC_BASE + GPIO_OTYPER_OFF)
#define GPIOC_PUPDR           REG32(LCR_GPIOC_BASE + GPIO_PUPDR_OFF)
#define GPIOC_IDR             REG32(LCR_GPIOC_BASE + GPIO_IDR_OFF)
#define GPIOC_BSRR            REG32(LCR_GPIOC_BASE + GPIO_BSRR_OFF)
#define GPIOC_BRR             REG32(LCR_GPIOC_BASE + GPIO_BRR_OFF)

#define GPIOF_MODER           REG32(LCR_GPIOF_BASE + GPIO_MODER_OFF)
#define GPIOF_OTYPER          REG32(LCR_GPIOF_BASE + GPIO_OTYPER_OFF)
#define GPIOF_PUPDR           REG32(LCR_GPIOF_BASE + GPIO_PUPDR_OFF)
#define GPIOF_IDR             REG32(LCR_GPIOF_BASE + GPIO_IDR_OFF)
#define GPIOF_BSRR            REG32(LCR_GPIOF_BASE + GPIO_BSRR_OFF)
#define GPIOF_BRR             REG32(LCR_GPIOF_BASE + GPIO_BRR_OFF)

#define LCR_IR_SWITCH_PIN     (1UL << 14) /* PC14 [STATIC] high = IR mode */
#define LCR_BTN_TEST_FIELDS   0x0c000000UL
#define LCR_BTN_TEST_PULLUP   0x04000000UL
#define LCR_IR_SWITCH_FIELDS  0x30000000UL
#define LCR_IR_SWITCH_PULLUP  0x10000000UL
#define LCR_BTN_MODE_FIELDS   0x0000c000UL
#define LCR_BTN_MODE_PULLUP   0x00004000UL

#define LCR_PF6_MODE_MASK     0x00003000UL
#define LCR_PF6_MODE_OUT      0x00001000UL
#define LCR_PB9_MODE_MASK     0x000c0000UL
#define LCR_PB9_MODE_OUT      0x00040000UL
#define LCR_PA8_PA9_MODES     0x000f0000UL
#define LCR_PA8_OUT_PA9_AF    0x00090000UL
#define LCR_PA10_MODE_MASK    0x00300000UL
#define LCR_PA10_AF           0x00200000UL
#define LCR_PA10_PULL_MASK    0x00300000UL
#define LCR_PA10_PULLUP       0x00100000UL
#define LCR_PA11_FIELDS       0x00c00000UL
#define LCR_PA11_PULLUP       0x00400000UL

/* -------------------------------------------------------------------------- */
/* USART1 / SysTick                                                           */
/* -------------------------------------------------------------------------- */
#define USART1_STS            REG32(LCR_USART1_BASE + 0x00UL)
#define USART1_DAT            REG32(LCR_USART1_BASE + 0x04UL)
#define USART1_BRR            REG32(LCR_USART1_BASE + 0x08UL)
#define USART1_CR1            REG32(LCR_USART1_BASE + 0x0CUL)
#define USART1_CR2            REG32(LCR_USART1_BASE + 0x10UL)
#define USART1_CR3            REG32(LCR_USART1_BASE + 0x14UL)
#define USART_TXDE            0x0080UL
#define USART_TC              0x0040UL
#define USART_RXNE            0x0020UL
#define USART_RXNEIE          0x0020UL
#define USART_RX_ERRORS       0x000fUL /* PE | FE | NF | ORE */

#define SYSTICK_CTRL          REG32(LCR_SYSTICK_BASE + 0x00UL)
#define SYSTICK_LOAD          REG32(LCR_SYSTICK_BASE + 0x04UL)
#define SYSTICK_VAL           REG32(LCR_SYSTICK_BASE + 0x08UL)
#define SYSTICK_COUNTFLAG     (1UL << 16)

#define SYSTICK_TICKS_PER_US  6UL   /* 48 MHz core / 8 = 6 MHz external SysTick */
#define SYSTICK_TICKS_PER_MS  6000UL
#define TICK_RELOAD_1MS       47999UL  /* 48 MHz core clock * 1 ms - 1 */

#define RCC_EVENT_CFG         REG32(LCR_RCC_BASE + 0x08UL)
#define FLASH_ACR             REG32(LCR_FLASH_BASE + 0x00UL)

/* -------------------------------------------------------------------------- */
/* AFIO / EXTI / TIM4 / NVIC                                                  */
/* -------------------------------------------------------------------------- */
#define AFIO_EXTICR3          REG32(LCR_AFIO_BASE + 0x10UL)
#define EXTI_IMR              REG32(LCR_EXTI_BASE + 0x00UL)
#define EXTI_EMR              REG32(LCR_EXTI_BASE + 0x04UL)
#define EXTI_RTSR             REG32(LCR_EXTI_BASE + 0x08UL)
#define EXTI_FTSR             REG32(LCR_EXTI_BASE + 0x0CUL)
#define EXTI_PR               REG32(LCR_EXTI_BASE + 0x14UL)
#define EXTI_IRQ_MASK         (1UL << 11)

#define TIM4_CR1              REG32(LCR_TIM4_BASE + 0x00UL)
#define TIM4_DIER             REG32(LCR_TIM4_BASE + 0x0CUL)
#define TIM4_SR               REG32(LCR_TIM4_BASE + 0x10UL)
#define TIM4_EGR              REG32(LCR_TIM4_BASE + 0x14UL)
#define TIM4_CNT              REG32(LCR_TIM4_BASE + 0x24UL)
#define TIM4_PSC              REG32(LCR_TIM4_BASE + 0x28UL)
#define TIM4_ARR              REG32(LCR_TIM4_BASE + 0x2CUL)

#define TIM4_PSC_1MHZ         47UL    /* 48 MHz core / 48 = 1 MHz */
#define TIM4_ARR_15MS         15000UL /* 15 ms gap timeout */

#define NVIC_IPR_BASE         0xE000E400UL
#define NVIC_ICPR_BASE        0xE000E280UL
#define NVIC_ISER_BASE        0xE000E100UL
#define NVIC_ICER_BASE        0xE000E180UL
#define NVIC_IRQ8_17_MASK     0x00020100UL
#define NVIC_IRQ20_MASK       (1UL << 20)

/* -------------------------------------------------------------------------- */
/* ADC (read-only battery path only)                                          */
/* -------------------------------------------------------------------------- */
#define ADC_STS               REG32(LCR_ADC1_BASE + 0x00UL)
#define ADC_CTRL1             REG32(LCR_ADC1_BASE + 0x04UL)
#define ADC_CTRL2             REG32(LCR_ADC1_BASE + 0x08UL)
#define ADC_TIME_HI           REG32(LCR_ADC1_BASE + 0x0CUL)
#define ADC_TIME_MID          REG32(LCR_ADC1_BASE + 0x10UL)
#define ADC_TIME_LO           REG32(LCR_ADC1_BASE + 0x14UL)
#define ADC_SEQ1              REG32(LCR_ADC1_BASE + 0x30UL)
#define ADC_SEQ2              REG32(LCR_ADC1_BASE + 0x34UL)
#define ADC_SEQ3              REG32(LCR_ADC1_BASE + 0x38UL)
#define ADC_DAT               REG32(LCR_ADC1_BASE + 0x50UL)
#define ADC_STS2              REG32(LCR_ADC1_BASE + 0x54UL)
#define ADC_SWSTART           0x00500000UL
#define ADC_STS_ENDC          (1UL << 1)
#define ADC_STS2_READY        (1UL << 5)
#define ADC_STS2_CLEAR        (1UL << 6)

/* RTC / TIM3 comparator capture registers (N32G032 layout as used by stock). */
#define RTC_BASE_REG          0x40002400UL
#define RTC_CR                REG32(RTC_BASE_REG + 0x00UL)
#define RTC_SR                REG32(RTC_BASE_REG + 0x04UL)
#define RTC_CFG_A             REG32(RTC_BASE_REG + 0x10UL)
#define RTC_CFG_B             REG32(RTC_BASE_REG + 0x14UL)
#define RTC_CFG_C             REG32(RTC_BASE_REG + 0x18UL)
#define RTC_CMP_CTRL          REG32(RTC_BASE_REG + 0x40UL)
#define RTC_CMP_A             REG32(RTC_BASE_REG + 0x44UL)
#define RTC_CMP_B             REG32(RTC_BASE_REG + 0x48UL)

#define TIM3_CR1              REG32(LCR_TIM3_BASE + 0x00UL)
#define TIM3_DIER             REG32(LCR_TIM3_BASE + 0x0CUL)
#define TIM3_SR               REG32(LCR_TIM3_BASE + 0x10UL)
#define TIM3_EGR              REG32(LCR_TIM3_BASE + 0x14UL)
#define TIM3_CNT              REG32(LCR_TIM3_BASE + 0x24UL)
#define TIM3_PSC              REG32(LCR_TIM3_BASE + 0x28UL)
#define TIM3_ARR              REG32(LCR_TIM3_BASE + 0x2CUL)

#define BAT_SCALE             4940UL

/* -------------------------------------------------------------------------- */
/* TIM6 (5 ms periodic tick) and TIM8 (PB8 buzzer PWM CH1 / PB9 backlight CH2) */
/* -------------------------------------------------------------------------- */
#define TIM6_CR1              REG32(LCR_TIM6_BASE + 0x00UL)
#define TIM6_DIER             REG32(LCR_TIM6_BASE + 0x0CUL)
#define TIM6_SR               REG32(LCR_TIM6_BASE + 0x10UL)
#define TIM6_EGR              REG32(LCR_TIM6_BASE + 0x14UL)
#define TIM6_CNT              REG32(LCR_TIM6_BASE + 0x24UL)
#define TIM6_PSC              REG32(LCR_TIM6_BASE + 0x28UL)
#define TIM6_ARR              REG32(LCR_TIM6_BASE + 0x2CUL)

#define TIM8_CR1              REG32(LCR_TIM8_BASE + 0x00UL)
#define TIM8_DIER             REG32(LCR_TIM8_BASE + 0x0CUL)
#define TIM8_SR               REG32(LCR_TIM8_BASE + 0x10UL)
#define TIM8_EGR              REG32(LCR_TIM8_BASE + 0x14UL)
#define TIM8_CCMR1            REG32(LCR_TIM8_BASE + 0x18UL)
#define TIM8_CCER             REG32(LCR_TIM8_BASE + 0x20UL)
#define TIM8_CNT              REG32(LCR_TIM8_BASE + 0x24UL)
#define TIM8_PSC              REG32(LCR_TIM8_BASE + 0x28UL)
#define TIM8_ARR              REG32(LCR_TIM8_BASE + 0x2CUL)
#define TIM8_CCR1             REG32(LCR_TIM8_BASE + 0x34UL)
#define TIM8_CCR2             REG32(LCR_TIM8_BASE + 0x38UL)
#define TIM8_BDTR             REG32(LCR_TIM8_BASE + 0x44UL)

#endif /* OPENLCR_C_REGS_H */
