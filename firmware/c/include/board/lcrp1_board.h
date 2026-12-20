/* OpenLCR-P1 Dev-Board Header & HAL Contract (C99 / C11 / C++).
 *
 * Targets Cortex-M0 (thumbv6m-none-eabi, N32G032 register family).
 * N32G032 register and board constants used by the C firmware.
 *
 * Pin status legend:
 *   [HW]     Verified on physical unit (standalone bring-up)
 *   [STATIC] High-confidence from stock v1.2.0 disassembly (not PCB-probed)
 */

#ifndef OPENLCR_P1_BOARD_H
#define OPENLCR_P1_BOARD_H

#include <stdint.h>
#include <stdbool.h>

/* -------------------------------------------------------------------------- */
/* Memory & persistence layout                                                */
/* -------------------------------------------------------------------------- */
#define LCR_APP_BASE             0x08001800UL
#define LCR_PERSIST_PAGE_START   0x0800FE00UL  /* 512 B erase page */
#define LCR_PERSIST_RECORD_ADDR  0x0800FE00UL  /* Combined record, 48 B */
#define LCR_PERSIST_MAGIC        0x4F4C4350UL
#define LCR_FLASH_END            0x08010000UL
#define LCR_FLASH_PAGE_SIZE      0x00000200UL
#define LCR_MSP_TOP              0x200018C8UL  /* Proven SRAM lower bound */

/* -------------------------------------------------------------------------- */
/* Clocks & defaults                                                          */
/* -------------------------------------------------------------------------- */
#define LCR_HSI_HZ            8000000UL
#define LCR_STOCK_SYSCLK_HZ   48000000UL
#define LCR_UART_BAUD         115200UL
#define LCR_TIM8_HZ           2700UL
#define LCR_AUTO_OFF_DEFAULT_MS 60000UL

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

/* -------------------------------------------------------------------------- */
/* OpenLCR-P1 HAL API (Arduino-like ergonomics, C99). The first C11 safe     */
/* shell is implemented under firmware/c/ using Clang + LLD. Probe drive and  */
/* PF6 boost remain opt-in safety-gated modules.                             */
/* -------------------------------------------------------------------------- */

typedef enum {
    LCR_BTN_NONE = 0,
    LCR_BTN_TEST = 1 << 0,  /* PC13 */
    LCR_BTN_MODE = 1 << 1,  /* PF7 */
} lcr_button_mask_t;

typedef struct {
    uint8_t width;
    uint8_t height;
    uint8_t x_offset;
    uint8_t y_offset;
    uint8_t madctl;
} lcr_lcd_geometry_t;

/* Core & power */
void     lcr_init(void);                /* Clock, PA8 latch, PF6 low, safe GPIO */
void     lcr_delay_ms(uint32_t ms);
uint32_t lcr_millis(void);
void     lcr_power_off(void);           /* BL off, LCD off, PF6 low, PA8 low */

/* Display & backlight */
void lcr_lcd_init(uint8_t rotation);    /* 0..3; default 1 matches stock */
void lcr_lcd_backlight(bool on);        /* PB9 active high (PWM later) */
void lcr_lcd_clear(uint16_t rgb565);
void lcr_lcd_fill_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t rgb565);
void lcr_lcd_draw_text(uint8_t x, uint8_t y, const char *text, uint16_t fg, uint16_t bg);

/* Audio */
void lcr_beep_ms(uint16_t duration_ms); /* PB8 TIM8_CH1 @ 2.7 kHz */

/* Input */
uint8_t lcr_buttons_read_raw(void);     /* Returns lcr_button_mask_t */
uint8_t lcr_buttons_poll_event(void);   /* Stock codes: 33/37/38, 43/47/48 */

/* Serial (USART1 TX -> CH341 USB) */
void lcr_uart_init(uint32_t baud);
void lcr_uart_putc(char c);
void lcr_uart_puts(const char *s);

/* Read-only analog (safe channels) */
uint16_t lcr_adc_read_avg(uint8_t channel, uint8_t sample_sel, uint8_t count);
uint16_t lcr_battery_raw_scaled(void);  /* Channel 8; calibration unverified */

#endif /* OPENLCR_P1_BOARD_H */
