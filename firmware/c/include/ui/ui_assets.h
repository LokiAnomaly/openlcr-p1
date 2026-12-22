/* Static 6x12 ASCII glyph table (current-UI subset with index map) and stock
 * bitmap resources. */
#ifndef OPENLCR_C_UI_ASSETS_H
#define OPENLCR_C_UI_ASSETS_H

#include <stdint.h>

#define UI_FONT_FIRST  32U
#define UI_FONT_LAST   126U
#define UI_FONT_GLYPHS 75U
#define UI_FONT_WIDTH  6U
#define UI_FONT_HEIGHT 12U

extern const uint8_t g_ui_font6x12[UI_FONT_GLYPHS][UI_FONT_HEIGHT];

/* Return the 12-row glyph for a printable ASCII byte, or the blank glyph when
 * the subset does not contain it. */
const uint8_t *ui_font_lookup(uint8_t codepoint);
extern const uint8_t g_ui_logo_bits[216];      /* 93 x 18, MSB-first rows, 0=fg */
extern const uint8_t g_ui_warning_bits[44];    /* 14 x 22, MSB-first rows, 0=fg */
extern const uint8_t g_ui_battery_bits[108];   /* 21 x 36, MSB-first rows, 0=fg */

#endif
