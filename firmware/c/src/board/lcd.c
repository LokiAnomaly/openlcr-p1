/* ST7735-compatible 128x128 bit-banged LCD driver and 6x12 UTF-8 text.
 *
 * Hardware mapping, reset timing, initialization table and orientation follow
 * the verified early bring-up / stock init sequences.  Rendering is deliberately
 * simple: partial windows are used wherever the UI needs to update only part
 * of a screen; there is no framebuffer (32 KiB of colour pixels would not fit
 * the verified SRAM window).
 */
#include "lcd.h"

#include "board.h"
#include "config.h"
#include "i18n.h"
#include "ui_assets.h"

#define LCD_RST_PIN   LCR_LCD_RST_PIN
#define LCD_DC_PIN    LCR_LCD_DC_PIN
#define LCD_CS_PIN    LCR_LCD_CS_PIN
#define LCD_SCK_PIN   LCR_LCD_SCK_PIN
#define LCD_MOSI_PIN  LCR_LCD_MOSI_PIN

#define LCD_FG_COLOR  0xffffU
#define LCD_BG_COLOR  0x0000U

/* CS is asserted once in lcr_lcd_init and stays low: the panel is the only
 * device on this bit-banged port.  Each bit is clocked MSB-first: set/clear
 * MOSI, raise SCK, lower SCK.  Keeping MOSI setup and SCK high each at least
 * one store apart preserves the verified stock timing margins. */
static inline __attribute__((always_inline)) void lcd_raw_byte(uint8_t value)
{
#define LCD_SEND_BIT(mask) do { \
        if ((value & (uint8_t)(mask)) != 0U) { \
            GPIOB_BSRR = LCD_MOSI_PIN; \
        } else { \
            GPIOB_BRR = LCD_MOSI_PIN; \
        } \
        GPIOB_BSRR = LCD_SCK_PIN; \
        GPIOB_BRR = LCD_SCK_PIN; \
    } while (0)
    LCD_SEND_BIT(0x80U);
    LCD_SEND_BIT(0x40U);
    LCD_SEND_BIT(0x20U);
    LCD_SEND_BIT(0x10U);
    LCD_SEND_BIT(0x08U);
    LCD_SEND_BIT(0x04U);
    LCD_SEND_BIT(0x02U);
    LCD_SEND_BIT(0x01U);
#undef LCD_SEND_BIT
}

static void lcd_command(uint8_t command)
{
    GPIOB_BRR = LCD_DC_PIN;
    lcd_raw_byte(command);
}

static void lcd_data(uint8_t data)
{
    GPIOB_BSRR = LCD_DC_PIN;
    lcd_raw_byte(data);
}

static void lcd_limits(uint8_t start, uint8_t end)
{
    lcd_data(0);
    lcd_data(start);
    lcd_data(0);
    lcd_data(end);
}

/* Logical 0..127 coordinates; panel orientation-1 offsets are X+1, Y+2. */
static void lcd_window(uint8_t x0, uint8_t x1, uint8_t y0, uint8_t y1)
{
    lcd_command(0x2a);
    lcd_limits((uint8_t)(x0 + 1U), (uint8_t)(x1 + 1U));
    lcd_command(0x2b);
    lcd_limits((uint8_t)(y0 + 2U), (uint8_t)(y1 + 2U));
    lcd_command(0x2c);
}

void lcd_display_off(void)
{
    lcd_command(0x28);
}

/* ST7735 setup table matching the verified stock initialization order:
 * entries are count, command, data[count]...; 0xff terminates.  The logical
 * window stays orientation 1 (MADCTL 0x68 after DISPON). */
static const uint8_t lcd_setup[] = {
    3, 0xb1, 0x00, 0x2c, 0x2b,
    3, 0xb2, 0x00, 0x01, 0x01,
    6, 0xb3, 0x00, 0x01, 0x01, 0x00, 0x01, 0x01,
    1, 0xb4, 0x03,
    3, 0xb9, 0xff, 0x83, 0x47,
    3, 0xc0, 0xa2, 0x02, 0x84,
    1, 0xc1, 0x02,
    2, 0xc2, 0x0a, 0x00,
    2, 0xc3, 0x8a, 0x2a,
    2, 0xc4, 0x8a, 0xee,
    1, 0xc5, 0x09,
    0, 0x20,
    1, 0xc7, 0x10,
    1, 0x36, 0x08,
    16, 0xe0, 0x0c, 0x1c, 0x1b, 0x1a, 0x2f, 0x28, 0x20, 0x24,
    0x23, 0x22, 0x2a, 0x36, 0x00, 0x05, 0x00, 0x10,
    16, 0xe1, 0x0c, 0x1a, 0x1a, 0x1a, 0x2e, 0x27, 0x21, 0x24,
    0x24, 0x22, 0x2a, 0x35, 0x00, 0x05, 0x00, 0x10,
    1, 0x3a, 0x05,
    0, 0x29,
    0xff,
};

/* Backlight stays off through reset, register setup and the black GRAM
 * clear.  The caller lights the already-complete first frame, so neither a
 * warm nor a cold boot shows GRAM/init transients. */
void lcr_lcd_init(uint8_t rotation)
{
    (void)rotation; /* stock rotation 1 (MADCTL 0x68) */
    RCC_APB2ENR |= RCC_APB2_GPIOB;
    lcr_lcd_backlight(false);

    /* Drive CS low (asserted), DC/SCK/MOSI low, then switch to output mode. */
    GPIOB_BRR = LCD_CS_PIN | LCD_DC_PIN | LCD_SCK_PIN | LCD_MOSI_PIN;
    GPIOB_MODER = (GPIOB_MODER & ~0xcc003f00UL) | 0x44001500UL;

    /* Reset timing: high 1 ms, low 10 ms, high 120 ms + 120 ms. */
    GPIOB_BSRR = LCD_RST_PIN;
    lcr_delay_ms(1);
    GPIOB_BRR = LCD_RST_PIN;
    lcr_delay_ms(10);
    GPIOB_BSRR = LCD_RST_PIN;
    lcr_delay_ms(120);
    lcr_delay_ms(120);

    lcd_command(0x11); /* sleep out */
    lcr_delay_ms(120);

    const uint8_t *p = lcd_setup;
    for (;;) {
        uint8_t count = *p++;
        if (count == 0xffU) {
            break;
        }
        uint8_t command = *p++;
        lcd_command(command);
        while (count-- != 0U) {
            lcd_data(*p++);
        }
    }

    lcd_command(0x36);
    lcd_data(0x68);

    lcr_lcd_clear(LCD_BG_COLOR);
    lcr_delay_ms(200);
}

void lcr_lcd_backlight(bool on)
{
    /* Latch the level before switching to output so PB9 never glitches high
     * when it was previously an alternate-function or input pin. */
    if (on) {
        GPIOB_BSRR = LCR_LCD_BL_PIN;
    } else {
        GPIOB_BRR = LCR_LCD_BL_PIN;
    }
    GPIOB_OTYPER &= ~LCR_LCD_BL_PIN;
    GPIOB_MODER = (GPIOB_MODER & ~LCR_PB9_MODE_MASK) | LCR_PB9_MODE_OUT;
}

static void lcd_fill_pixels(uint32_t count, uint16_t color)
{
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)color;
    GPIOB_BSRR = LCD_DC_PIN; /* data stream: set DC once */
    while (count-- != 0UL) {
        lcd_raw_byte(hi);
        lcd_raw_byte(lo);
    }
}

void lcr_lcd_clear(uint16_t rgb565)
{
    lcd_window(0, 127, 0, 127);
    lcd_fill_pixels((uint32_t)LCR_LCD_WIDTH * (uint32_t)LCR_LCD_HEIGHT, rgb565);
}

void lcr_lcd_fill_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t rgb565)
{
    if (w == 0U || h == 0U || x >= LCR_LCD_WIDTH || y >= LCR_LCD_HEIGHT) {
        return;
    }
    if ((uint16_t)x + w > LCR_LCD_WIDTH) {
        w = (uint8_t)(LCR_LCD_WIDTH - x);
    }
    if ((uint16_t)y + h > LCR_LCD_HEIGHT) {
        h = (uint8_t)(LCR_LCD_HEIGHT - y);
    }
    lcd_window(x, (uint8_t)(x + w - 1U), y, (uint8_t)(y + h - 1U));
    lcd_fill_pixels((uint32_t)w * (uint32_t)h, rgb565);
}

/* Emit one RGB565 pixel.  Always inlined so every pixel stream keeps the
 * same store order and timing as the original per-loop code. */
static inline __attribute__((always_inline))
void lcd_emit_pixel(bool on, uint8_t hi_fg, uint8_t lo_fg,
                    uint8_t hi_bg, uint8_t lo_bg)
{
    if (on) {
        lcd_raw_byte(hi_fg);
        lcd_raw_byte(lo_fg);
    } else {
        lcd_raw_byte(hi_bg);
        lcd_raw_byte(lo_bg);
    }
}

/* Draw one pre-resolved 6x12 glyph at an already validated position. */
static void lcd_draw_glyph(uint8_t x, uint8_t y, const uint8_t *glyph,
                           uint16_t fg, uint16_t bg)
{
    uint8_t hi_fg = (uint8_t)(fg >> 8);
    uint8_t lo_fg = (uint8_t)fg;
    uint8_t hi_bg = (uint8_t)(bg >> 8);
    uint8_t lo_bg = (uint8_t)bg;
    lcd_window(x, (uint8_t)(x + UI_FONT_WIDTH - 1U),
               y, (uint8_t)(y + UI_FONT_HEIGHT - 1U));
    GPIOB_BSRR = LCD_DC_PIN;
    for (uint8_t row = 0U; row < UI_FONT_HEIGHT; ++row) {
        uint8_t bits = glyph[row];
        for (uint8_t col = 0U; col < UI_FONT_WIDTH; ++col) {
            lcd_emit_pixel((bits & (uint8_t)(1U << col)) != 0U,
                           hi_fg, lo_fg, hi_bg, lo_bg);
        }
    }
}

void lcr_lcd_draw_char12(uint8_t x, uint8_t y, char c, uint16_t fg, uint16_t bg)
{
    if (x + UI_FONT_WIDTH > LCR_LCD_WIDTH || y + UI_FONT_HEIGHT > LCR_LCD_HEIGHT) {
        return;
    }
    lcd_draw_glyph(x, y, ui_font_lookup((uint32_t)(uint8_t)c), fg, bg);
}

/* Draw a UTF-8 string in 6x12 cells.  All glyphs of the string are streamed
 * through one LCD window (12 rows, row-major) instead of issuing one window
 * command per character.  Text is clipped to the right/bottom screen edge. */
void lcr_lcd_draw_text12(uint8_t x, uint8_t y, const char *text, uint16_t fg, uint16_t bg)
{
    if (text == 0 || x >= LCR_LCD_WIDTH || y + UI_FONT_HEIGHT > LCR_LCD_HEIGHT) {
        return;
    }
    uint8_t max_cells = (uint8_t)((LCR_LCD_WIDTH - x) / UI_FONT_WIDTH);
    const uint8_t *glyphs[21];
    uint8_t cells = 0U;
    const char *p = text;
    while (*p != '\0' && cells < max_cells && cells < 21U) {
        uint32_t cp = i18n_utf8_next(&p);
        if (cp == 0U) {
            break;
        }
        glyphs[cells++] = ui_font_lookup(cp);
    }
    if (cells == 0U) {
        return;
    }

    uint8_t hi_fg = (uint8_t)(fg >> 8);
    uint8_t lo_fg = (uint8_t)fg;
    uint8_t hi_bg = (uint8_t)(bg >> 8);
    uint8_t lo_bg = (uint8_t)bg;

    lcd_window(x, (uint8_t)(x + cells * UI_FONT_WIDTH - 1U),
               y, (uint8_t)(y + UI_FONT_HEIGHT - 1U));
    GPIOB_BSRR = LCD_DC_PIN;
    for (uint8_t row = 0U; row < UI_FONT_HEIGHT; ++row) {
        for (uint8_t i = 0U; i < cells; ++i) {
            uint8_t bits = glyphs[i][row];
            for (uint8_t col = 0U; col < UI_FONT_WIDTH; ++col) {
                lcd_emit_pixel((bits & (uint8_t)(1U << col)) != 0U,
                               hi_fg, lo_fg, hi_bg, lo_bg);
            }
        }
    }
}

void lcr_lcd_draw_bitmap(uint8_t x, uint8_t y, const uint8_t *bits,
                         uint8_t width, uint8_t height,
                         uint16_t fg, uint16_t bg, bool zero_fg)
{
    if (width == 0U || height == 0U || x + width > LCR_LCD_WIDTH
        || y + height > LCR_LCD_HEIGHT) {
        return;
    }
    uint8_t hi_fg = (uint8_t)(fg >> 8);
    uint8_t lo_fg = (uint8_t)fg;
    uint8_t hi_bg = (uint8_t)(bg >> 8);
    uint8_t lo_bg = (uint8_t)bg;
    uint16_t stride = (uint16_t)((width + 7U) / 8U);

    lcd_window(x, (uint8_t)(x + width - 1U), y, (uint8_t)(y + height - 1U));
    GPIOB_BSRR = LCD_DC_PIN;
    for (uint8_t row = 0U; row < height; ++row) {
        const uint8_t *line = bits + (uint32_t)row * stride;
        for (uint8_t col = 0U; col < width; ++col) {
            uint8_t bit = (uint8_t)((line[col >> 3] >> (7U - (col & 7U))) & 1U);
            bool on = zero_fg ? (bit == 0U) : (bit != 0U);
            lcd_emit_pixel(on, hi_fg, lo_fg, hi_bg, lo_bg);
        }
    }
}

void lcr_lcd_draw_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                       uint16_t rgb565)
{
    /* Axis-aligned schematic segments are extremely common; a single window
     * write is far faster than one full window command per pixel. */
    if (y0 == y1) {
        int16_t xa = (x0 < x1) ? x0 : x1;
        int16_t xb = (x0 < x1) ? x1 : x0;
        if (y0 >= 0 && y0 < (int16_t)LCR_LCD_HEIGHT) {
            if (xa < 0) xa = 0;
            if (xb >= (int16_t)LCR_LCD_WIDTH) xb = (int16_t)LCR_LCD_WIDTH - 1;
            if (xa <= xb) {
                lcr_lcd_fill_rect((uint8_t)xa, (uint8_t)y0,
                                  (uint8_t)(xb - xa + 1), 1U, rgb565);
            }
        }
        return;
    }
    if (x0 == x1) {
        int16_t ya = (y0 < y1) ? y0 : y1;
        int16_t yb = (y0 < y1) ? y1 : y0;
        if (x0 >= 0 && x0 < (int16_t)LCR_LCD_WIDTH) {
            if (ya < 0) ya = 0;
            if (yb >= (int16_t)LCR_LCD_HEIGHT) yb = (int16_t)LCR_LCD_HEIGHT - 1;
            if (ya <= yb) {
                lcr_lcd_fill_rect((uint8_t)x0, (uint8_t)ya,
                                  1U, (uint8_t)(yb - ya + 1), rgb565);
            }
        }
        return;
    }
    int16_t dx = (x1 >= x0) ? (int16_t)(x1 - x0) : (int16_t)(x0 - x1);
    int16_t dy = (y1 >= y0) ? (int16_t)(y1 - y0) : (int16_t)(y0 - y1);
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = (int16_t)(dx - dy);

    for (;;) {
        if (x0 >= 0 && x0 < (int16_t)LCR_LCD_WIDTH
            && y0 >= 0 && y0 < (int16_t)LCR_LCD_HEIGHT) {
            lcr_lcd_fill_rect((uint8_t)x0, (uint8_t)y0, 1U, 1U, rgb565);
        }
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int16_t e2 = (int16_t)(err * 2);
        if (e2 > -dy) {
            err = (int16_t)(err - dy);
            x0 = (int16_t)(x0 + sx);
        }
        if (e2 < dx) {
            err = (int16_t)(err + dx);
            y0 = (int16_t)(y0 + sy);
        }
    }
}
