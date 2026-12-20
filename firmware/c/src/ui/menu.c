/* Flat Tools overlay: Sensors, settings, diagnostics, calibration and about.
 * Dedicated Sensors page hosts DHT and Potentiometer modules; the Test mode
 * row cycles manual Auto/Continuity/Live R modes.
 *
 * Layout is a single vertical list with six visible rows per page (10 items ->
 * two pages).  Moving within a page repaints only the two affected rows; a
 * page change repaints only the list rows and the page badge, leaving the
 * title/divider/hint untouched.  Full redraws are used only for detail pages.
 *
 * Editing settings updates the RAM copy immediately; flash is written once on
 * exit (or before a power-off path) through storage_save_all(), which also
 * rewrites the calibration record because the safe page erases as a unit.
 */
#include "menu.h"

#include "adc.h"
#include "board.h"
#include "calibration.h"
#include "config.h"
#include "i18n.h"
#include "inputs.h"
#include "lcd.h"
#include "measure_extra.h"
#include "settings.h"
#include "storage.h"

#define MENU_FG        0xffffU
#define MENU_BG        0x0000U
#define MENU_DIM       0xa534U
#define MENU_ACCENT    0x04dbU

#define MENU_VISIBLE_ROWS 6U
#define MENU_ROW_Y0       22U
#define MENU_ROW_STEP     15U
#define MENU_REPEAT_TICKS 18U /* ~90 ms while ZENER is held in the list */

/* List order; must match kMenuItems[]. */
enum {
    ITEM_SENSORS = 0,
    ITEM_TEST_MODE,
    ITEM_AVERAGING,
    ITEM_CONT_THRESH,
    ITEM_BUZZER,
    ITEM_AUTO_OFF,
    ITEM_CALIBRATION,
    ITEM_DIAGNOSTICS,
    ITEM_DEFAULTS,
    ITEM_ABOUT,
    ITEM_COUNT
};

typedef enum {
    SCREEN_LIST = 0,
    SCREEN_SENSORS,
    SCREEN_CALIBRATION,
    SCREEN_DIAGNOSTICS,
    SCREEN_CONFIRM_RESET,
    SCREEN_ABOUT
} menu_screen_t;

static const text_id_t kMenuItems[ITEM_COUNT] = {
    STR_MENU_SENSORS,
    STR_MENU_TEST_MODE,
    STR_MENU_AVERAGING,
    STR_MENU_CONT_THRESH,
    STR_MENU_BUZZER,
    STR_MENU_AUTO_OFF,
    STR_MENU_CALIBRATION,
    STR_MENU_DIAGNOSTICS,
    STR_MENU_DEFAULTS,
    STR_MENU_ABOUT,
};

#define MENU_ITEM_COUNT ((uint8_t)ITEM_COUNT)
#define MENU_PAGES \
    ((uint8_t)((MENU_ITEM_COUNT + MENU_VISIBLE_ROWS - 1U) / MENU_VISIBLE_ROWS))

static uint8_t g_selected;
static uint8_t g_page;
static uint8_t g_sensors_sel;
static menu_screen_t g_screen;
static bool g_dirty;
static bool g_nav_repeat;
static uint8_t g_nav_repeat_ticks;

static uint8_t centered_x(const char *s)
{
    uint8_t cells = i18n_text_cells(s);
    uint8_t width = (cells > 21U) ? 126U : (uint8_t)(cells * 6U);
    return (uint8_t)((128U - width) / 2U);
}

static void text_at(uint8_t x, uint8_t y, const char *s, uint16_t fg, uint16_t bg)
{
    lcr_lcd_draw_text12(x, y, s, fg, bg);
}

static void text_centered(uint8_t y, const char *s, uint16_t fg)
{
    text_at(centered_x(s), y, s, fg, MENU_BG);
}

static void screen_begin(void)
{
    ui_invalidate_cache();
    lcr_lcd_clear(MENU_BG);
}

static void draw_title_divider(text_id_t title)
{
    text_centered(6U, LCR_TR(title), MENU_FG);
    lcr_lcd_fill_rect(0U, 20U, 128U, 1U, MENU_DIM);
}

/* Format a decimal uint32 into a caller buffer (size >= 11). */
static void format_u32(uint32_t value, char out[11])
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
}

static void draw_label_value(uint8_t y, text_id_t label, uint32_t value)
{
    const char *lbl = LCR_TR(label);
    char num[11];
    format_u32(value, num);
    text_at(4U, y, lbl, MENU_FG, MENU_BG);
    uint8_t x = (uint8_t)(4U + i18n_text_cells(lbl) * 6U);
    text_at(x, y, num, MENU_FG, MENU_BG);
}

static uint8_t row_y(uint8_t slot)
{
    return (uint8_t)(MENU_ROW_Y0 + slot * MENU_ROW_STEP);
}

static const char *item_value_text(uint8_t item)
{
    const openlcr_settings_t *s = settings_const();
    switch (item) {
    case ITEM_SENSORS:
        if (s->test_mode == (uint8_t)SETTINGS_TEST_DHT) {
            return LCR_TR(STR_TEST_DHT);
        }
        if (s->test_mode == (uint8_t)SETTINGS_TEST_POT) {
            return LCR_TR(STR_TEST_POT);
        }
        return 0;
    case ITEM_TEST_MODE:
        switch ((settings_test_mode_t)s->test_mode) {
        case SETTINGS_TEST_CONTINUITY: return LCR_TR(STR_TEST_CONT);
        case SETTINGS_TEST_LIVE_R: return LCR_TR(STR_TEST_LIVER);
        case SETTINGS_TEST_AUTO:
        default: return LCR_TR(STR_TEST_AUTO);
        }
    case ITEM_CONT_THRESH:
        switch ((settings_continuity_t)s->continuity_code) {
        case SETTINGS_CONT_5OHM: return LCR_TR(STR_CONT_5);
        case SETTINGS_CONT_50OHM: return LCR_TR(STR_CONT_50);
        case SETTINGS_CONT_100OHM: return LCR_TR(STR_CONT_100);
        case SETTINGS_CONT_10OHM:
        default: return LCR_TR(STR_CONT_10);
        }
    case ITEM_AVERAGING:
        if (s->averaging_code == (uint8_t)SETTINGS_AVG_2X) {
            return LCR_TR(STR_AVG_2X);
        }
        if (s->averaging_code == (uint8_t)SETTINGS_AVG_4X) {
            return LCR_TR(STR_AVG_4X);
        }
        return LCR_TR(STR_AVG_1X);
    case ITEM_BUZZER:
        return settings_buzzer_text();
    case ITEM_AUTO_OFF:
        switch ((settings_auto_off_t)s->auto_off_code) {
        case SETTINGS_AUTO_OFF_30S:
            return LCR_TR(STR_AUTO_30S);
        case SETTINGS_AUTO_OFF_60S:
            return LCR_TR(STR_AUTO_60S);
        case SETTINGS_AUTO_OFF_120S:
            return LCR_TR(STR_AUTO_120S);
        case SETTINGS_AUTO_OFF_OFF:
        default:
            return LCR_TR(STR_OFF);
        }
    default:
        return 0;
    }
}

static void draw_row(uint8_t item, bool selected)
{
    if (item >= MENU_ITEM_COUNT) {
        return;
    }
    uint8_t slot = (uint8_t)(item - (uint8_t)(g_page * MENU_VISIBLE_ROWS));
    if (slot >= MENU_VISIBLE_ROWS) {
        return;
    }
    uint8_t y = row_y(slot);
    uint16_t fg = selected ? MENU_BG : MENU_FG;
    uint16_t bg = selected ? MENU_FG : MENU_BG;
    lcr_lcd_fill_rect(0U, (uint8_t)(y - 1U), 128U, 14U, bg);
    text_at(4U, y, LCR_TR(kMenuItems[item]), fg, bg);

    const char *value = item_value_text(item);
    if (value != 0) {
        uint8_t cells = i18n_text_cells(value);
        uint8_t x = (uint8_t)(128U - 4U - cells * 6U);
        text_at(x, y, value, fg, bg);
    }
}

static void draw_page_badge(void)
{
    char badge[4];
    badge[0] = (char)('1' + g_page);
    badge[1] = '/';
    badge[2] = (char)('0' + MENU_PAGES);
    badge[3] = '\0';
    text_at((uint8_t)(128U - 3U * 6U - 3U), 3U, badge, MENU_FG, MENU_BG);
}

/* Repaint only the six list rows and the page badge (used on page changes).
 * Rows occupy y=21..110; the title/divider at the top and hint at y=114 stay
 * untouched, so no full-screen clear is needed. */
static void draw_page_rows(void)
{
    lcr_lcd_fill_rect(0U, 21U, 128U, 90U, MENU_BG);
    draw_page_badge();

    uint8_t first = (uint8_t)(g_page * MENU_VISIBLE_ROWS);
    for (uint8_t i = 0U; i < MENU_VISIBLE_ROWS; ++i) {
        uint8_t item = (uint8_t)(first + i);
        if (item >= MENU_ITEM_COUNT) {
            break;
        }
        draw_row(item, item == g_selected);
    }
}

static void draw_list_full(void)
{
    screen_begin();
    text_at(4U, 3U, LCR_TR(STR_MENU_TITLE), MENU_FG, MENU_BG);
    draw_page_badge();
    lcr_lcd_fill_rect(0U, 17U, 128U, 1U, MENU_DIM);
    draw_page_rows();
    text_centered(114U, LCR_TR(STR_MENU_HINT), MENU_FG);
}

static void advance_selection(void)
{
    uint8_t old_item = g_selected;
    g_selected = (uint8_t)((g_selected + 1U) % MENU_ITEM_COUNT);
    uint8_t new_page = (uint8_t)(g_selected / MENU_VISIBLE_ROWS);
    if (new_page != g_page) {
        g_page = new_page;
        draw_page_rows();
    } else {
        draw_row(old_item, false);
        draw_row(g_selected, true);
    }
}

static void draw_sensor_row(uint8_t slot, text_id_t label_id, bool active,
                            bool selected)
{
    uint8_t y = (uint8_t)(34U + slot * 16U);
    uint16_t fg = selected ? MENU_BG : MENU_FG;
    uint16_t bg = selected ? MENU_FG : MENU_BG;
    lcr_lcd_fill_rect(0U, (uint8_t)(y - 1U), 128U, 14U, bg);
    text_at(4U, y, LCR_TR(label_id), fg, bg);
    const char *v = LCR_TR(active ? STR_ON : STR_OFF);
    uint8_t cells = i18n_text_cells(v);
    text_at((uint8_t)(128U - 4U - cells * 6U), y, v, fg, bg);
}

static void draw_sensors_detail(void)
{
    const openlcr_settings_t *cfg = settings_const();
    screen_begin();
    draw_title_divider(STR_MENU_SENSORS);
    draw_sensor_row(0U, STR_TEST_DHT, cfg->test_mode == (uint8_t)SETTINGS_TEST_DHT,
                    g_sensors_sel == 0U);
    draw_sensor_row(1U, STR_POT_TITLE, cfg->test_mode == (uint8_t)SETTINGS_TEST_POT,
                    g_sensors_sel == 1U);
    text_centered(112U, LCR_TR(STR_SENSOR_HINT), MENU_FG);
}

static void draw_calibration_detail(void)
{
    screen_begin();
    draw_title_divider(STR_MENU_CALIBRATION);
    draw_label_value(34U, STR_DIAG_SCALE, (uint32_t)adc_get_scale());
    draw_label_value(46U, STR_DIAG_T21, (uint32_t)g_cal_payload[8]);
    draw_label_value(58U, STR_DIAG_T20, (uint32_t)g_cal_payload[7]);
    draw_label_value(70U, STR_DIAG_T10, (uint32_t)g_cal_payload[6]);
    text_centered(112U, LCR_TR(STR_CAL_HINT), MENU_FG);
}

/* Approximate 4-segment battery gauge drawn from the stock battery ADC
 * reading.  Thresholds are indicative (3.3 V low-battery floor; 3-step
 * bands up to 4.2 V), not a calibrated fuel gauge. */
static void draw_battery_icon(uint8_t x, uint8_t y, uint32_t mv)
{
    uint16_t color = (mv <= 3300UL) ? 0xf800U : MENU_FG;
    lcr_lcd_fill_rect(x, y, 22U, 1U, color);
    lcr_lcd_fill_rect(x, (uint8_t)(y + 10U), 22U, 1U, color);
    lcr_lcd_fill_rect(x, y, 1U, 11U, color);
    lcr_lcd_fill_rect((uint8_t)(x + 21U), y, 1U, 11U, color);
    lcr_lcd_fill_rect((uint8_t)(x + 22U), (uint8_t)(y + 3U), 2U, 5U, color);
    uint8_t bars;
    if (mv <= 3300UL) {
        bars = 1U;
    } else if (mv < 3600UL) {
        bars = 2U;
    } else if (mv < 3900UL) {
        bars = 3U;
    } else {
        bars = 4U;
    }
    for (uint8_t i = 0U; i < bars; ++i) {
        lcr_lcd_fill_rect((uint8_t)(x + 3U + i * 4U), (uint8_t)(y + 2U),
                          3U, 7U, color);
    }
}

static void draw_diagnostics_detail(void)
{
    screen_begin();
    draw_title_divider(STR_MENU_DIAGNOSTICS);

    uint16_t scaled = adc_average_scaled(LCR_ADC_CH_BATTERY, 12U, 10U);
    uint32_t battery_mv = (uint32_t)scaled * 2UL;
    const char *bat_lbl = LCR_TR(STR_BAT);
    char num[11];
    format_u32(battery_mv, num);
    text_at(4U, 34U, bat_lbl, MENU_FG, MENU_BG);
    uint8_t x = (uint8_t)(4U + i18n_text_cells(bat_lbl) * 6U);
    text_at(x, 34U, num, MENU_FG, MENU_BG);
    text_at((uint8_t)(x + i18n_text_cells(num) * 6U), 34U, "mV", MENU_FG, MENU_BG);
    draw_battery_icon(96U, 32U, battery_mv);

    draw_label_value(52U, STR_DIAG_SCALE, (uint32_t)adc_get_scale());
    draw_label_value(68U, STR_DIAG_T21, (uint32_t)g_cal_payload[8]);
    draw_label_value(80U, STR_DIAG_T20, (uint32_t)g_cal_payload[7]);
    draw_label_value(92U, STR_DIAG_T10, (uint32_t)g_cal_payload[6]);
    text_centered(112U, LCR_TR(STR_DETAIL_HINT), MENU_FG);
}

static void draw_confirm_reset(void)
{
    screen_begin();
    draw_title_divider(STR_MENU_DEFAULTS);
    text_centered(50U, LCR_TR(STR_CONFIRM_RESET), MENU_FG);
    text_centered(112U, LCR_TR(STR_HINT_NO_YES), MENU_FG);
}

/* Convert the compiler __DATE__ format ("Mmm dd yyyy") to ISO "yyyy-mm-dd".
 * Accepts an already-ISO string unchanged; falls back to a bounded copy. */
static void format_iso_date(const char *src, char out[11])
{
    static const char kMonths[12][4] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    uint8_t month = 0U;
    for (uint8_t i = 0U; i < 12U; ++i) {
        if (src[0] == kMonths[i][0] && src[1] == kMonths[i][1] && src[2] == kMonths[i][2]) {
            month = (uint8_t)(i + 1U);
            break;
        }
    }
    if (month != 0U && src[3] == ' ' && src[6] == ' '
        && src[7] >= '0' && src[7] <= '9') {
        out[0] = src[7];
        out[1] = src[8];
        out[2] = src[9];
        out[3] = src[10];
        out[4] = '-';
        out[5] = (char)('0' + (month / 10U));
        out[6] = (char)('0' + (month % 10U));
        out[7] = '-';
        out[8] = (src[4] == ' ') ? '0' : src[4];
        out[9] = src[5];
        out[10] = '\0';
        return;
    }
    uint8_t n = 0U;
    while (src[n] != '\0' && n < 10U) {
        out[n] = src[n];
        ++n;
    }
    out[n] = '\0';
}

/* Draw "Built: <compile date>" centered in ISO yyyy-mm-dd format. */
static void draw_built_line(uint8_t y)
{
    const char *label = LCR_TR(STR_ABOUT_BUILT);
    char iso[11];
    format_iso_date(OPENLCR_BUILD_DATE, iso);
    char line[24];
    uint8_t n = 0U;
    while (*label != '\0' && n < 20U) {
        line[n++] = *label++;
    }
    if (n < 21U) {
        line[n++] = ' ';
    }
    uint8_t i = 0U;
    while (iso[i] != '\0' && n < 23U) {
        line[n++] = iso[i++];
    }
    line[n] = '\0';
    text_centered(y, line, MENU_DIM);
}

static void draw_about(void)
{
    screen_begin();
    draw_title_divider(STR_MENU_ABOUT);
    text_centered(32U, OPENLCR_VERSION_STRING, MENU_FG);
    draw_built_line(46U);
    text_centered(62U, LCR_TR(STR_ABOUT_CREATED_BY), MENU_DIM);
    text_centered(74U, LCR_TR(STR_ABOUT_AUTHOR), MENU_FG);
    text_centered(86U, LCR_TR(STR_ABOUT_GITHUB), MENU_ACCENT);
    text_centered(112U, LCR_TR(STR_DETAIL_HINT), MENU_FG);
}

void menu_open(void)
{
    g_selected = 0U;
    g_page = 0U;
    g_sensors_sel = 0U;
    g_screen = SCREEN_LIST;
    g_nav_repeat = false;
    g_nav_repeat_ticks = 0U;
    draw_list_full();
}

void menu_flush_settings(void)
{
#if OPENLCR_FULL_FLASH
    g_dirty = false; /* full-flash profile has no persistent settings storage */
#else
    if (g_dirty && storage_save_all()) {
        g_dirty = false;
    }
#endif
}

void menu_tick_5ms(void)
{
    if (!g_nav_repeat) {
        return;
    }
    if (g_screen != SCREEN_LIST || !input_mode_pressed()) {
        g_nav_repeat = false;
        g_nav_repeat_ticks = 0U;
        return;
    }
    ++g_nav_repeat_ticks;
    if (g_nav_repeat_ticks >= MENU_REPEAT_TICKS) {
        g_nav_repeat_ticks = 0U;
        advance_selection();
    }
}

static menu_result_t handle_list_event(uint8_t event)
{
    switch (event) {
    case INPUT_EVENT_MODE_SHORT:
        g_nav_repeat = false;
        advance_selection();
        return MENU_RESULT_CONTINUE;
    case INPUT_EVENT_MODE_LONG:
        /* Hold ZENER to keep scrolling; release stops via MODE_REL/raw poll. */
        g_nav_repeat = true;
        g_nav_repeat_ticks = 0U;
        advance_selection();
        return MENU_RESULT_CONTINUE;
    case INPUT_EVENT_MODE_REL:
        g_nav_repeat = false;
        g_nav_repeat_ticks = 0U;
        return MENU_RESULT_CONTINUE;
    case INPUT_EVENT_TEST_SHORT:
        switch (g_selected) {
        case ITEM_SENSORS:
            g_screen = SCREEN_SENSORS;
            g_sensors_sel = (settings_const()->test_mode == (uint8_t)SETTINGS_TEST_POT) ? 1U : 0U;
            draw_sensors_detail();
            break;
        case ITEM_TEST_MODE:
            settings_step_test_mode();
            g_dirty = true;
            draw_row(g_selected, true);
            break;
        case ITEM_CONT_THRESH:
            settings_step_continuity();
            g_dirty = true;
            draw_row(g_selected, true);
            break;
        case ITEM_AVERAGING:
            settings_step_averaging();
            g_dirty = true;
            draw_row(g_selected, true);
            break;
        case ITEM_BUZZER:
            settings_toggle_buzzer();
            g_dirty = true;
            draw_row(g_selected, true);
            if (settings_const()->buzzer_on != 0U) {
                lcr_beep_schedule(50U);
            }
            break;
        case ITEM_AUTO_OFF:
            settings_step_auto_off();
            g_dirty = true;
            draw_row(g_selected, true);
            break;
        case ITEM_CALIBRATION:
            g_screen = SCREEN_CALIBRATION;
            draw_calibration_detail();
            break;
        case ITEM_DIAGNOSTICS:
            g_screen = SCREEN_DIAGNOSTICS;
            draw_diagnostics_detail();
            break;
        case ITEM_DEFAULTS:
            g_screen = SCREEN_CONFIRM_RESET;
            draw_confirm_reset();
            break;
        case ITEM_ABOUT:
            g_screen = SCREEN_ABOUT;
            draw_about();
            break;
        default:
            break;
        }
        return MENU_RESULT_CONTINUE;
    default:
        return MENU_RESULT_CONTINUE;
    }
}

menu_result_t menu_handle_event(uint8_t event)
{
    if (event == INPUT_EVENT_MODE_REL) {
        g_nav_repeat = false;
        g_nav_repeat_ticks = 0U;
    }
    if (g_screen == SCREEN_LIST) {
        return handle_list_event(event);
    }
    /* ZENER long in any detail page acts as Back to the list. */
    if (event == INPUT_EVENT_MODE_LONG) {
        g_screen = SCREEN_LIST;
        g_nav_repeat = false;
        draw_list_full();
        return MENU_RESULT_CONTINUE;
    }
    if (g_screen == SCREEN_SENSORS) {
        switch (event) {
        case INPUT_EVENT_MODE_SHORT:
            g_sensors_sel = (g_sensors_sel != 0U) ? 0U : 1U;
            draw_sensors_detail();
            return MENU_RESULT_CONTINUE;
        case INPUT_EVENT_TEST_SHORT: {
            openlcr_settings_t *cfg = settings_get();
            uint8_t desired = (g_sensors_sel == 0U) ? (uint8_t)SETTINGS_TEST_DHT
                                                    : (uint8_t)SETTINGS_TEST_POT;
            cfg->test_mode = (cfg->test_mode == desired) ? (uint8_t)SETTINGS_TEST_AUTO
                                                         : desired;
            g_dirty = true;
            draw_sensors_detail();
            return MENU_RESULT_CONTINUE;
        }
        default:
            return MENU_RESULT_CONTINUE;
        }
    }
    if (g_screen == SCREEN_CONFIRM_RESET) {
        switch (event) {
        case INPUT_EVENT_TEST_SHORT: /* OK = yes, restore defaults */
            settings_reset_defaults();
            g_dirty = true;
            g_screen = SCREEN_LIST;
            draw_list_full();
            return MENU_RESULT_CONTINUE;
        case INPUT_EVENT_MODE_SHORT: /* back = no */
            g_screen = SCREEN_LIST;
            draw_list_full();
            return MENU_RESULT_CONTINUE;
        default:
            return MENU_RESULT_CONTINUE;
        }
    }
    if (g_screen == SCREEN_CALIBRATION) {
        switch (event) {
        case INPUT_EVENT_TEST_SHORT: /* OK = recalibrate */
            menu_flush_settings();
            return MENU_RESULT_RECALIBRATE;
        case INPUT_EVENT_MODE_SHORT:
            g_screen = SCREEN_LIST;
            draw_list_full();
            return MENU_RESULT_CONTINUE;
        default:
            return MENU_RESULT_CONTINUE;
        }
    }
    /* Diagnostics and about detail pages: OK or back returns. */
    switch (event) {
    case INPUT_EVENT_TEST_SHORT:
    case INPUT_EVENT_MODE_SHORT:
        g_screen = SCREEN_LIST;
        draw_list_full();
        return MENU_RESULT_CONTINUE;
    default:
        return MENU_RESULT_CONTINUE;
    }
}
