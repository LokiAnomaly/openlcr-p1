/* OpenLCR-P1 board constants and pin map for the N32G032 (Cortex-M0).
 *
 * Register and interface declarations live in regs.h, board.h, lcd.h,
 * inputs.h, probe.h and adc.h.  Pin status legend:
 *   [HW]     Verified on physical unit (standalone bring-up)
 *   [STATIC] High-confidence from stock v1.2.0 disassembly (not PCB-probed)
 */

#ifndef OPENLCR_P1_BOARD_H
#define OPENLCR_P1_BOARD_H

#include <stdint.h>
#include <stdbool.h>

/* -------------------------------------------------------------------------- */
/* Memory layout                                                              */
/* -------------------------------------------------------------------------- */
#define LCR_MSP_TOP              0x200018C8UL  /* Proven SRAM lower bound */

/* -------------------------------------------------------------------------- */
/* Clocks & defaults                                                          */
/* -------------------------------------------------------------------------- */
#define LCR_HSI_HZ            8000000UL
#define LCR_STOCK_SYSCLK_HZ   48000000UL
#define LCR_UART_BAUD         115200UL
#define LCR_TIM8_HZ           2700UL

/* -------------------------------------------------------------------------- */
/* Peripheral bases (N32G032)                                                 */
/* -------------------------------------------------------------------------- */
#define LCR_SYSTICK_BASE      0xE000E010UL
#define LCR_RCC_BASE          0x40021000UL
#define LCR_FLASH_BASE        0x40022000UL
#define LCR_AFIO_BASE         0x40010000UL
#define LCR_EXTI_BASE         0x40010400UL
#define LCR_GPIOA_BASE        0x40010800UL
#define LCR_GPIOB_BASE        0x40010C00UL
#define LCR_GPIOC_BASE        0x40011000UL
#define LCR_GPIOD_BASE        0x40011400UL
#define LCR_GPIOF_BASE        0x40011C00UL
#define LCR_SPI1_BASE         0x40012000UL
#define LCR_USART1_BASE       0x40013800UL
#define LCR_ADC1_BASE         0x40020800UL
#define LCR_TIM3_BASE         0x40000400UL
#define LCR_TIM4_BASE         0x40000800UL
#define LCR_TIM6_BASE         0x40001000UL
#define LCR_TIM8_BASE         0x40013400UL

/* -------------------------------------------------------------------------- */
/* Board pin masks                                                            */
/* -------------------------------------------------------------------------- */
#define LCR_PWR_LATCH_PIN     (1U << 8)   /* PA8  [HW] active high */
#define LCR_ZENER_EN_PIN      (1U << 6)   /* PF6  [STATIC] keep LOW by default */
#define LCR_CAL_IND_PIN       (1U << 3)   /* PB3  [STATIC] brackets calibration */

#define LCR_LCD_RST_PIN       (1U << 4)   /* PB4  [HW] */
#define LCR_LCD_DC_PIN        (1U << 5)   /* PB5  [HW] */
#define LCR_LCD_CS_PIN        (1U << 6)   /* PB6  [HW] active low */
#define LCR_LCD_BL_PIN        (1U << 9)   /* PB9  [HW] active high */
#define LCR_LCD_SCK_PIN       (1U << 13)  /* PB13 [HW] */
#define LCR_LCD_MOSI_PIN      (1U << 15)  /* PB15 [HW] */

#define LCR_LCD_WIDTH         128U
#define LCR_LCD_HEIGHT        128U
#define LCR_LCD_DEFAULT_ROT   1U

#define LCR_BUZZER_PIN        (1U << 8)   /* PB8  [STATIC] TIM8_CH1 AF5 */

#define LCR_BTN_TEST_PIN      (1U << 13)  /* PC13 [HW] active low */
#define LCR_BTN_MODE_PIN      (1U << 7)   /* PF7  [STATIC] active low */

#define LCR_UART_TX_PIN       (1U << 9)   /* PA9  [HW] AF4 -> CH341 */
#define LCR_IR_PIN            (1U << 11)  /* PA11 [STATIC] EXTI11 / TIM4 */

#define LCR_ADC_CH_CAL        0U          /* [STATIC] */
#define LCR_ADC_CH_PROBE1     1U          /* PA1 [STATIC] */
#define LCR_ADC_CH_ZENER      2U          /* [STATIC] */
#define LCR_ADC_CH_PROBE2     3U          /* PA3 [STATIC] */
#define LCR_ADC_CH_PROBE3     6U          /* PA6 [STATIC] */
#define LCR_ADC_CH_BATTERY    8U          /* [STATIC] */

#endif /* OPENLCR_P1_BOARD_H */
