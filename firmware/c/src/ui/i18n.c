/* Localization core: string table lookup and UTF-8 helpers.
 *
 * Each language is a data-only file under firmware/c/lang/ containing the
 * designated initializer entries for every text_id_t value.  Add a language
 * by adding OPENLCR_LANG_xx to config.h, adding a branch here that includes
 * its data file, and supplying any non-ASCII glyphs through ui_font_lookup().
 * Unsupported builds fail at compile time instead of shipping a partial UI.
 */
#include "i18n.h"
#include "config.h"

/* Select the language data file.  Language files contain only the
 * designated-initializer entries for kStrings[] (pure data, no code). */
static const char *const kStrings[STR_COUNT] = {
#if OPENLCR_LANG == OPENLCR_LANG_EN
#include "../../lang/lang_en.inc"
#else
#error "OPENLCR_LANG has no string table in firmware/c/lang/"
#endif
};

const char *i18n_text(text_id_t id)
{
    if ((uint32_t)id >= (uint32_t)STR_COUNT) {
        return "";
    }
    const char *s = kStrings[id];
    return (s != 0) ? s : "";
}

uint32_t i18n_utf8_next(const char **cursor)
{
    const uint8_t *p = (const uint8_t *)(*cursor);
    uint8_t lead = *p;
    if (lead == 0U) {
        return 0U;
    }
    if (lead < 0x80U) {
        *cursor = (const char *)(p + 1);
        return (uint32_t)lead;
    }

    uint32_t cp;
    uint8_t continuation;
    if ((lead & 0xe0U) == 0xc0U) {
        cp = (uint32_t)(lead & 0x1fU);
        continuation = 1U;
    } else if ((lead & 0xf0U) == 0xe0U) {
        cp = (uint32_t)(lead & 0x0fU);
        continuation = 2U;
    } else if ((lead & 0xf8U) == 0xf0U) {
        cp = (uint32_t)(lead & 0x07U);
        continuation = 3U;
    } else {
        *cursor = (const char *)(p + 1);
        return 0xfffdU;
    }

    ++p;
    while (continuation != 0U) {
        uint8_t byte = *p;
        if ((byte & 0xc0U) != 0x80U) {
            *cursor = (const char *)p;
            return 0xfffdU;
        }
        cp = (cp << 6) | (uint32_t)(byte & 0x3fU);
        ++p;
        --continuation;
    }
    *cursor = (const char *)p;
    return cp;
}

uint8_t i18n_text_cells(const char *text)
{
    uint8_t cells = 0U;
    const char *p = text;
    while (*p != '\0' && cells < 255U) {
        (void)i18n_utf8_next(&p);
        ++cells;
    }
    return cells;
}
