#include "ui_text.h"

uint8_t ui_text_cells(const char *text)
{
    uint8_t cells = 0U;
    while (text[cells] != '\0' && cells < 255U) {
        ++cells;
    }
    return cells;
}

uint8_t ui_center_x_cells(uint8_t cells)
{
    if (cells > 21U) {
        return 0U;
    }
    uint8_t rem = (uint8_t)(21U - cells);
    uint8_t x = (uint8_t)((rem / 2U) * 6U);
    if ((rem & 1U) != 0U) {
        x = (uint8_t)(x + 3U);
    }
    return x;
}

uint8_t ui_format_u32(uint32_t value, char out[11])
{
    char rev[10];
    uint8_t n = 0U;
    if (value == 0UL) {
        rev[n++] = '0';
    } else {
        while (value != 0UL && n < 10U) {
            rev[n++] = (char)('0' + (value % 10UL));
            value /= 10UL;
        }
    }
    for (uint8_t i = 0U; i < n; ++i) {
        out[i] = rev[n - 1U - i];
    }
    out[n] = '\0';
    return n;
}

bool ui_text_same(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

void ui_text_copy(char *dst, const char *src, uint8_t cap)
{
    uint8_t i = 0U;
    while (i + 1U < cap && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

void ui_text_append(char *dst, uint8_t *length, const char *src, uint8_t limit)
{
    uint8_t n = *length;
    while (n < limit && *src != '\0') {
        dst[n++] = *src++;
    }
    dst[n] = '\0';
    *length = n;
}
