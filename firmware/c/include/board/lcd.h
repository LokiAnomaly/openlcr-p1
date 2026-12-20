/* ST7735-compatible 128x128 LCD driver and 6x12 UTF-8 text API. */
#ifndef OPENLCR_C_LCD_H
#define OPENLCR_C_LCD_H

#include "regs.h"

void lcr_lcd_init(uint8_t rotation);
void lcr_lcd_backlight(bool on);
void lcr_lcd_clear(uint16_t rgb565);
void lcr_lcd_fill_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint16_t rgb565);
void lcr_lcd_draw_text12(uint8_t x, uint8_t y, const char *text, uint16_t fg, uint16_t bg);
void lcr_lcd_draw_char12(uint8_t x, uint8_t y, char c, uint16_t fg, uint16_t bg);
void lcr_lcd_draw_bitmap(uint8_t x, uint8_t y, const uint8_t *bits,
                         uint8_t width, uint8_t height,
                         uint16_t fg, uint16_t bg, bool zero_fg);
void lcr_lcd_draw_line(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                       uint16_t rgb565);
void lcd_display_off(void);

#endif /* OPENLCR_C_LCD_H */
