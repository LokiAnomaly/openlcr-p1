/* Manual/continuous test modes: Continuity, Live R, Potentiometer and
 * experimental DHT11/DHT22 sensor test.
 *
 * Resistance modes use the fast bounded measure_manual_resistance() primitive
 * (one socket pair per main-loop tick) with TEST cancellation polling, so the
 * UI/buttons stay responsive.  PB3 is raised once on entering/resuming the
 * active mode and lowered on Hold/menu/Zener/IR/low-battery/power-off; probe
 * pins return to analog between readings.
 *
 * Potentiometer mode measures all three socket pairs, identifies the wiper and
 * end terminals, reports total/legs/position in real time, flags WEAR when
 * leg sums mismatch total or TRACK OPEN/fault after loss of continuity, and
 * keeps min/max position span + fault count on the ZENER-toggled info page.
 *
 * DHT11/DHT22 mode probes all six pinout permutations (cached mapping first),
 * auto-detects DHT11 vs DHT22, retries each candidate once with a stronger
 * sense pull-up, shows a realistic sensor/pinout graphic and value-only
 * partial refresh, and exposes a ZENER-toggled info page with type/pinout/raw
 * bytes/checksum/frame/error/last-status diagnostics.  Experimental caveats:
 * wrong candidates briefly bias the sensor through the frontend resistors and
 * pin current/voltage is unverified; an external 4.7k-10k DATA pull-up is
 * recommended.
 */
#include "manual.h"

#include "board.h"
#include "dht.h"
#include "dht_decode.h"
#include "i18n.h"
#include "inputs.h"
#include "lcd.h"
#include "math.h"
#include "measure.h"
#include "measure_extra.h"
#include "probe.h"
#include "regs.h"
#include "settings.h"
#include "ui_assets.h"

#define MANUAL_BG     0x0000U
#define MANUAL_FG     0xffffU
#define MANUAL_DIM    0xa534U
#define MANUAL_ACCENT 0x07e0U

#define SCAN_PERIOD_TICKS 40U  /* 200 ms between completed resistance updates */
#define DHT_SETTLE_TICKS  200U /* 1 s settle per pinout candidate */
#define DHT_OFF_TICKS      10U /* 50 ms power-off between candidates */
#define DHT_RETRY_TICKS    20U /* 100 ms stronger-pull-up retry on candidate */
#define DHT11_PERIOD_TICKS 200U/* 1 s between DHT11 reads */
#define DHT22_PERIOD_TICKS 400U/* 2 s between DHT22 reads */
#define DHT_DETECTING_STATUS 3U
#define PAIR_COUNT 3U

typedef struct {
    bool res_valid;
    uint64_t res_deci;
    uint8_t ra;
    uint8_t rb;
    bool pot_valid;
    bool pot_any_valid;
    uint64_t total;
    uint64_t leg_l;
    uint64_t leg_r;
    uint8_t wiper;
    uint8_t end_a;
    uint8_t end_b;
} manual_sample_t;

typedef struct {
    uint8_t valid[PAIR_COUNT];
    uint32_t value[PAIR_COUNT];
    uint8_t flag[PAIR_COUNT];
} manual_pairs_t;

static uint8_t g_active;
static uint8_t g_mode;
static uint8_t g_hold;
static uint8_t g_redraw;
static uint8_t g_info_page;
static uint8_t g_dht_powered;
static uint32_t g_next_tick;

/* Fast manual resistance pair measurement state. */
static manual_pairs_t g_pairs;
static uint8_t g_pair_step; /* PAIR_COUNT = idle; set by activate/stop */
static const uint8_t kPairR0[PAIR_COUNT] = {0U, 0U, 1U};
static const uint8_t kPairR1[PAIR_COUNT] = {1U, 2U, 2U};
static const uint8_t kPairR2[PAIR_COUNT] = {2U, 1U, 0U};

static uint8_t g_res_valid;
static uint64_t g_res_deci;
static uint8_t g_res_ra;
static uint8_t g_res_rb;

static uint8_t g_pot_valid;
static uint64_t g_pot_total;
static uint64_t g_pot_leg_l;
static uint64_t g_pot_leg_r;
static uint8_t g_pot_wiper;
static uint8_t g_pot_end_a;
static uint8_t g_pot_end_b;
static uint8_t g_pot_pos;
static uint8_t g_pot_track_status; /* 0 none, 1 OK, 2 WEAR, 3 OPEN */
static uint16_t g_pot_faults;
static uint8_t g_pot_min_pos;
static uint8_t g_pot_max_pos;

/* DHT state. */
static uint8_t g_dht_status;
static uint8_t g_dht_type;
static uint32_t g_dht_humi_tenths;
static int32_t g_dht_temp_tenths;
static dht_pinout_t g_dht_pinout;
static dht_pinout_t g_dht_last_pinout;
static uint8_t g_dht_last_valid;
static uint8_t g_dht_detected;
static uint8_t g_dht_detect_step;
static uint8_t g_dht_candidate_tries;
static uint8_t g_dht_try_strong;
static uint8_t g_dht_lock_strong;
static uint8_t g_dht_off_pending;
static uint8_t g_dht_finished;
static uint8_t g_dht_raw[5];
static uint8_t g_dht_have_raw;
static uint8_t g_dht_checksum_ok;
static uint8_t g_dht_last_status; /* 0 OK, 1 timeout, 2 checksum, 3 bad, 4 idle */
static uint32_t g_dht_frames;
static uint32_t g_dht_errors;

/* Screen incremental-draw state. */
static uint8_t g_res_bg_valid;
static uint8_t g_res_drawn_mode;
static uint8_t g_res_drawn_valid;
static uint8_t g_res_drawn_ra;
static uint8_t g_res_drawn_rb;
static char g_res_drawn_value[24];
static char g_res_drawn_status[24];

static uint8_t g_dht_bg_valid;
static uint8_t g_dht_drawn_type;
static uint8_t g_dht_drawn_detected;
static dht_pinout_t g_dht_drawn_pinout;
static uint8_t g_dht_drawn_state;
static uint8_t g_dht_drawn_recheck;
static char g_dht_drawn_hum[12];
static char g_dht_drawn_temp[12];

static uint8_t g_pot_bg_valid;
static uint8_t g_pot_drawn_valid;
static uint8_t g_pot_drawn_wiper;
static uint8_t g_pot_drawn_ea;
static uint8_t g_pot_drawn_eb;
static char g_pot_lines[4][24];

static uint8_t g_info_bg_valid;
static uint32_t g_pot_info_hash;
static uint32_t g_dht_info_hash;

/* Block-averaging accumulator (1x/2x/4x settings). */
static uint8_t g_acc_count;
static uint8_t g_acc_kind; /* 0 resistance, 1 pot */
static uint64_t g_acc_res;
static uint64_t g_acc_total;
static uint64_t g_acc_leg_l;
static uint64_t g_acc_leg_r;
static uint8_t g_acc_wiper;
static uint8_t g_acc_end_a;
static uint8_t g_acc_end_b;
static uint8_t g_acc_ra;
static uint8_t g_acc_rb;

static uint8_t text_cells(const char *s)
{
    return i18n_text_cells(s);
}

static uint8_t centered_x_cells(uint8_t cells)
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

static uint8_t centered_x(const char *s)
{
    return centered_x_cells(text_cells(s));
}

static void text_at(uint8_t x, uint8_t y, const char *s, uint16_t fg)
{
    lcr_lcd_draw_text12(x, y, s, fg, MANUAL_BG);
}

static void text_centered(uint8_t y, const char *s, uint16_t fg)
{
    text_at(centered_x(s), y, s, fg);
}

static bool mode_is_dht(uint8_t mode)
{
    return mode == (uint8_t)SETTINGS_TEST_DHT;
}

static bool text_same(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static void text_copy(char *dst, const char *src, uint8_t cap)
{
    uint8_t i = 0U;
    while (i + 1U < cap && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

static uint8_t format_u32(char *out, uint32_t value)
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

static void append_str(char *out, uint8_t *n, const char *s, uint8_t limit)
{
    while (*s != '\0' && *n < limit) {
        out[(*n)++] = *s++;
    }
    out[*n] = '\0';
}

static void format_tenths(int32_t tenths, char out[12])
{
    uint8_t n = 0U;
    uint32_t mag;
    if (tenths < 0) {
        out[n++] = '-';
        mag = (uint32_t)(-tenths);
    } else {
        mag = (uint32_t)tenths;
    }
    char digits[11];
    format_u32(digits, udiv32(mag, 10UL));
    for (uint8_t i = 0U; digits[i] != '\0' && n < 10U; ++i) {
        out[n++] = digits[i];
    }
    out[n++] = '.';
    out[n++] = (char)('0' + (mag % 10UL));
    out[n] = '\0';
}

static void format_ohms(uint64_t deciohm, char out[24])
{
    uint8_t n = 0U;
    uint32_t tenths;
    const char *unit;
    if (deciohm < 100000ULL) {
        tenths = (uint32_t)deciohm;
        unit = " OHM";
    } else if (deciohm < 100000000ULL) {
        tenths = udiv64_32(deciohm, 1000UL);
        unit = " KOHM";
    } else {
        tenths = udiv64_32(deciohm, 1000000UL);
        unit = " MOHM";
    }
    uint32_t whole = udiv32(tenths, 10UL);
    uint32_t frac = tenths - whole * 10UL;
    char digits[11];
    format_u32(digits, whole);
    append_str(out, &n, digits, 21U);
    append_str(out, &n, ".", 21U);
    char f[2];
    f[0] = (char)('0' + (frac % 10UL));
    f[1] = '\0';
    append_str(out, &n, f, 21U);
    append_str(out, &n, unit, 21U);
}

static void build_labeled(char *out, const char *label, const char *value)
{
    uint8_t n = 0U;
    out[0] = '\0';
    append_str(out, &n, label, 21U);
    append_str(out, &n, " ", 21U);
    append_str(out, &n, value, 21U);
}

static void draw_badge(void)
{
    lcr_lcd_fill_rect(0U, 2U, 24U, 14U, MANUAL_BG);
    if (g_hold != 0U) {
        text_at(0U, 4U, LCR_TR(STR_MANUAL_HOLD), MANUAL_DIM);
    }
}

static void frontend_enable(void)
{
    GPIOB_BSRR = (1UL << 3);
}

static void frontend_release(void)
{
    probe_configure(0x1000U);
    GPIOB_BRR = (1UL << 3);
}

static void patch_field(char *drawn, uint8_t cap, const char *value,
                        uint8_t x, uint8_t y, uint8_t w)
{
    if (text_same(drawn, value)) {
        return;
    }
    lcr_lcd_fill_rect(x, y, w, 12U, MANUAL_BG);
    text_at(x, y, value, MANUAL_FG);
    text_copy(drawn, value, cap);
}

static void patch_centered_row(char *drawn, uint8_t cap, const char *value,
                               uint8_t y, uint16_t fg)
{
    if (text_same(drawn, value)) {
        return;
    }
    lcr_lcd_fill_rect(0U, y, 128U, 12U, MANUAL_BG);
    text_centered(y, value, fg);
    text_copy(drawn, value, cap);
}

/* -------------------- DHT pinout & sensor logic -------------------- */

static bool dht_mapping_equal(const dht_pinout_t *a, const dht_pinout_t *b)
{
    return a->vdd == b->vdd && a->data == b->data && a->gnd == b->gnd;
}

static bool dht_step_mapping(uint8_t step, dht_pinout_t *out)
{
    if (g_dht_last_valid != 0U && step == 0U) {
        *out = g_dht_last_pinout;
        return true;
    }
    uint8_t target = (uint8_t)(step - ((g_dht_last_valid != 0U) ? 1U : 0U));
    uint8_t seen = 0U;
    for (uint8_t i = 0U; i < DHT_PINOUT_CANDIDATES; ++i) {
        dht_pinout_t cand;
        if (!dht_pinout_candidate(i, &cand)) {
            continue;
        }
        if (g_dht_last_valid != 0U && dht_mapping_equal(&cand, &g_dht_last_pinout)) {
            continue;
        }
        if (seen == target) {
            *out = cand;
            return true;
        }
        ++seen;
    }
    return false;
}

static void dht_power_candidate(uint32_t now)
{
    dht_pinout_t map;
    if (!dht_step_mapping(g_dht_detect_step, &map) || !dht_power_on(&map)) {
        dht_power_off();
        g_dht_powered = 0U;
        g_dht_finished = 1U;
        g_dht_status = (uint8_t)DHT_TIMEOUT;
        return;
    }
    g_dht_pinout = map;
    g_dht_powered = 1U;
    g_dht_candidate_tries = 0U;
    g_dht_try_strong = 0U;
    g_next_tick = now + DHT_SETTLE_TICKS;
}

static void dht_begin_detection(uint32_t now)
{
    if (g_dht_powered != 0U) {
        dht_power_off();
        g_dht_powered = 0U;
    }
    g_dht_type = DHT_TYPE_UNKNOWN;
    g_dht_detected = 0U;
    g_dht_detect_step = 0U;
    g_dht_off_pending = 0U;
    g_dht_finished = 0U;
    g_dht_try_strong = 0U;
    g_dht_status = DHT_DETECTING_STATUS;
    dht_power_candidate(now);
}

static bool dht_update_values(const uint8_t bytes[5])
{
    uint8_t type = dht_detect_type(bytes);
    if (type == DHT_TYPE_UNKNOWN) {
        return false;
    }
    g_dht_type = type;
    g_dht_humi_tenths = (uint32_t)dht_humidity_tenths(type, bytes);
    g_dht_temp_tenths = (int32_t)dht_temperature_tenths(type, bytes);
    return true;
}

static uint32_t dht_period_ticks(void)
{
    return (g_dht_type == DHT_TYPE_DHT11) ? DHT11_PERIOD_TICKS : DHT22_PERIOD_TICKS;
}

static void dht_save_raw(const uint8_t bytes[5], bool checksum_ok)
{
    for (uint32_t i = 0U; i < 5U; ++i) {
        g_dht_raw[i] = bytes[i];
    }
    g_dht_have_raw = 1U;
    g_dht_checksum_ok = checksum_ok ? 1U : 0U;
}

/* -------------------- Fast manual resistance/Pot -------------------- */

static bool rl_to_deci(uint32_t value, uint8_t flag, uint64_t *out)
{
    if (flag == 0U) {
        *out = (uint64_t)value;
        return true;
    }
    if (flag == 1U) {
        *out = (uint64_t)value * 1000ULL;
        return true;
    }
    if (flag == 2U) {
        *out = (uint64_t)value * 1000000ULL;
        return true;
    }
    return false;
}

static bool pair_has(uint8_t r0, uint8_t r1, uint8_t a, uint8_t b)
{
    return (r0 == a && r1 == b) || (r0 == b && r1 == a);
}

static void parse_pairs(bool potentiometer, manual_sample_t *sample)
{
    sample->res_valid = false;
    sample->pot_valid = false;
    sample->pot_any_valid = false;
    uint64_t vals[PAIR_COUNT] = {0ULL, 0ULL, 0ULL};
    bool ok[PAIR_COUNT] = {false, false, false};
    uint8_t count = 0U;
    for (uint8_t i = 0U; i < PAIR_COUNT; ++i) {
        if (g_pairs.valid[i] != 0U
            && rl_to_deci(g_pairs.value[i], g_pairs.flag[i], &vals[i])) {
            ok[i] = true;
            ++count;
        }
    }
    if (count == 0U) {
        return;
    }
    if (potentiometer) {
        sample->pot_any_valid = true;
        if (count < PAIR_COUNT) {
            return;
        }
        uint8_t big = 0U;
        for (uint8_t i = 1U; i < PAIR_COUNT; ++i) {
            if (vals[i] > vals[big]) {
                big = i;
            }
        }
        uint8_t end_a = kPairR0[big];
        uint8_t end_b = kPairR1[big];
        if (end_a > 2U || end_b > 2U || end_a == end_b) {
            return;
        }
        uint8_t wiper = (uint8_t)(3U - end_a - end_b);
        bool have_a = false;
        bool have_b = false;
        uint64_t leg_a = 0ULL;
        uint64_t leg_b = 0ULL;
        for (uint8_t i = 0U; i < PAIR_COUNT; ++i) {
            if (i == big) {
                continue;
            }
            if (pair_has(kPairR0[i], kPairR1[i], wiper, end_a)) {
                leg_a = vals[i];
                have_a = true;
            } else if (pair_has(kPairR0[i], kPairR1[i], wiper, end_b)) {
                leg_b = vals[i];
                have_b = true;
            }
        }
        if (!have_a || !have_b) {
            return;
        }
        if (end_a > end_b) {
            uint8_t t = end_a;
            end_a = end_b;
            end_b = t;
            uint64_t tl = leg_a;
            leg_a = leg_b;
            leg_b = tl;
        }
        sample->pot_valid = true;
        sample->total = vals[big];
        sample->leg_l = leg_a;
        sample->leg_r = leg_b;
        sample->wiper = wiper;
        sample->end_a = end_a;
        sample->end_b = end_b;
        return;
    }
    bool any = false;
    uint8_t best = 0U;
    uint64_t min = 0ULL;
    for (uint8_t i = 0U; i < PAIR_COUNT; ++i) {
        if (ok[i] && (!any || vals[i] < min)) {
            min = vals[i];
            best = i;
            any = true;
        }
    }
    if (any) {
        sample->res_valid = true;
        sample->res_deci = min;
        sample->ra = kPairR0[best];
        sample->rb = kPairR1[best];
    }
}

static void update_pot_sample(uint64_t total, uint64_t leg_l, uint64_t leg_r,
                              uint8_t wiper, uint8_t end_a, uint8_t end_b)
{
    g_pot_total = total;
    g_pot_leg_l = leg_l;
    g_pot_leg_r = leg_r;
    g_pot_wiper = wiper;
    g_pot_end_a = end_a;
    g_pot_end_b = end_b;
    uint64_t sum = leg_l + leg_r;
    if (sum > 0ULL && sum <= 0xffffffffULL) {
        uint32_t pos = udiv64_32(lmul64(leg_l, 100ULL), (uint32_t)sum);
        g_pot_pos = (uint8_t)((pos > 100UL) ? 100UL : pos);
    } else {
        g_pot_pos = 0U;
    }
    g_pot_track_status = 1U; /* OK */
    if (total > 0ULL && sum > total) {
        if ((sum - total) * 100ULL > total * 20ULL) {
            g_pot_track_status = 2U; /* WEAR */
        }
    } else if (total > sum) {
        if ((total - sum) * 100ULL > total * 20ULL) {
            g_pot_track_status = 2U;
        }
    }
    if (g_pot_min_pos == 0xffU && g_pot_max_pos == 0U) {
        g_pot_min_pos = g_pot_pos;
        g_pot_max_pos = g_pot_pos;
    } else {
        if (g_pot_pos < g_pot_min_pos) {
            g_pot_min_pos = g_pot_pos;
        }
        if (g_pot_pos > g_pot_max_pos) {
            g_pot_max_pos = g_pot_pos;
        }
    }
    g_pot_valid = 1U;
}

static void reset_accumulator(void)
{
    g_acc_count = 0U;
    g_acc_kind = 0U;
    g_acc_res = 0ULL;
    g_acc_total = 0ULL;
    g_acc_leg_l = 0ULL;
    g_acc_leg_r = 0ULL;
}

static bool accumulate_sample(bool potentiometer, const manual_sample_t *sample,
                              bool *cleared)
{
    *cleared = false;
    uint8_t factor = settings_averaging_factor();
    if (factor == 0U) {
        factor = 1U;
    }
    if (factor > 4U) {
        factor = 4U;
    }
    if (potentiometer) {
        if (!sample->pot_valid) {
            if (g_pot_valid != 0U) {
                ++g_pot_faults;
            } else if (sample->pot_any_valid && g_pot_track_status != 3U) {
                ++g_pot_faults;
            }
            if (g_pot_valid != 0U || sample->pot_any_valid
                || g_pot_track_status == 3U) {
                g_pot_track_status = 3U; /* OPEN/lost contact */
            } else {
                g_pot_track_status = 0U;
            }
            g_pot_valid = 0U;
            reset_accumulator();
            *cleared = true;
            return true;
        }
        if (g_acc_count == 0U || g_acc_kind != 1U
            || g_acc_wiper != sample->wiper || g_acc_end_a != sample->end_a
            || g_acc_end_b != sample->end_b) {
            g_acc_count = 0U;
            g_acc_kind = 1U;
            g_acc_total = 0ULL;
            g_acc_leg_l = 0ULL;
            g_acc_leg_r = 0ULL;
            g_acc_wiper = sample->wiper;
            g_acc_end_a = sample->end_a;
            g_acc_end_b = sample->end_b;
        }
        g_acc_total += sample->total;
        g_acc_leg_l += sample->leg_l;
        g_acc_leg_r += sample->leg_r;
        ++g_acc_count;
        if (g_acc_count < factor) {
            return false;
        }
        update_pot_sample(udiv64_32(g_acc_total, g_acc_count),
                          udiv64_32(g_acc_leg_l, g_acc_count),
                          udiv64_32(g_acc_leg_r, g_acc_count),
                          g_acc_wiper, g_acc_end_a, g_acc_end_b);
        reset_accumulator();
        return true;
    }
    if (!sample->res_valid) {
        g_res_valid = 0U;
        reset_accumulator();
        *cleared = true;
        return true;
    }
    if (g_acc_count == 0U || g_acc_kind != 0U
        || g_acc_ra != sample->ra || g_acc_rb != sample->rb) {
        g_acc_count = 0U;
        g_acc_kind = 0U;
        g_acc_res = 0ULL;
        g_acc_ra = sample->ra;
        g_acc_rb = sample->rb;
    }
    g_acc_res += sample->res_deci;
    ++g_acc_count;
    if (g_acc_count < factor) {
        return false;
    }
    g_res_deci = udiv64_32(g_acc_res, g_acc_count);
    g_res_ra = sample->ra;
    g_res_rb = sample->rb;
    g_res_valid = 1U;
    reset_accumulator();
    return true;
}

/* -------------------- Screen drawing -------------------- */

static const char *threshold_text(void)
{
    static const text_id_t ids[4] = {
        STR_CONT_5, STR_CONT_10, STR_CONT_50, STR_CONT_100
    };
    uint8_t code = settings_const()->continuity_code;
    if (code >= (uint8_t)SETTINGS_CONT_COUNT) {
        code = (uint8_t)SETTINGS_CONT_10OHM;
    }
    return LCR_TR(ids[code]);
}

static void resistance_screen_update(void)
{
    uint8_t valid = (g_res_valid != 0U) ? 1U : 0U;
    uint8_t ra = g_res_ra;
    uint8_t rb = g_res_rb;
    bool bg_changed = (g_res_bg_valid == 0U) || (g_res_drawn_mode != g_mode)
        || (g_res_drawn_valid != valid)
        || (valid != 0U && (g_res_drawn_ra != ra || g_res_drawn_rb != rb));
    if (bg_changed) {
        ui_draw_resistance_backdrop((g_mode == (uint8_t)SETTINGS_TEST_CONTINUITY) ? 0U : 1U,
                                    valid, ra, rb);
        draw_badge();
        if (g_mode == (uint8_t)SETTINGS_TEST_CONTINUITY) {
            char line[24];
            build_labeled(line, LCR_TR(STR_MANUAL_THRESH), threshold_text());
            text_centered(70U, line, MANUAL_DIM);
        }
        text_at(5U, 86U, LCR_TR(STR_VALUE), MANUAL_FG);
        text_centered(114U, LCR_TR(STR_MANUAL_HINT), MANUAL_FG);
        g_res_bg_valid = 1U;
        g_res_drawn_mode = g_mode;
        g_res_drawn_valid = valid;
        g_res_drawn_ra = ra;
        g_res_drawn_rb = rb;
        g_res_drawn_value[0] = '\0';
        g_res_drawn_status[0] = '\0';
    }
    char val[24];
    if (valid != 0U) {
        format_ohms(g_res_deci, val);
    } else {
        val[0] = '-'; val[1] = '-'; val[2] = '-'; val[3] = '\0';
    }
    patch_field(g_res_drawn_value, sizeof(g_res_drawn_value), val, 42U, 86U, 82U);
    char status[24];
    uint16_t fg = MANUAL_DIM;
    if (g_mode == (uint8_t)SETTINGS_TEST_CONTINUITY) {
        if (valid != 0U
            && g_res_deci <= (uint64_t)settings_continuity_ohms() * 10ULL) {
            text_copy(status, LCR_TR(STR_MANUAL_CONT_OK), sizeof(status));
            fg = MANUAL_ACCENT;
        } else {
            text_copy(status, LCR_TR(STR_MANUAL_OPEN), sizeof(status));
        }
    } else {
        if (valid != 0U) {
            text_copy(status, LCR_TR(g_hold ? STR_MANUAL_HOLD : STR_MANUAL_LIVE),
                      sizeof(status));
            fg = g_hold ? MANUAL_DIM : MANUAL_ACCENT;
        } else {
            text_copy(status, LCR_TR(STR_MANUAL_OPEN), sizeof(status));
        }
    }
    patch_centered_row(g_res_drawn_status, sizeof(g_res_drawn_status),
                       status, 100U, fg);
}

static const char *pot_status_text(void)
{
    if (g_pot_track_status == 1U) {
        return LCR_TR(STR_STATUS_OK);
    }
    if (g_pot_track_status == 2U) {
        return LCR_TR(STR_POT_WEAR);
    }
    return LCR_TR(STR_MANUAL_OPEN);
}

static void pot_info_screen_update(void)
{
    if (g_info_bg_valid == 0U) {
        ui_draw_manual_info_backdrop(LCR_TR(STR_POT_INFO), LCR_TR(STR_ZENER_BACK_HINT));
        draw_badge();
        g_info_bg_valid = 1U;
        g_pot_info_hash = 0U;
    }
    uint32_t hash = ((uint32_t)g_pot_valid | ((uint32_t)g_pot_pos << 8)
        | ((uint32_t)g_pot_wiper << 16) | ((uint32_t)g_pot_track_status << 20)
        | ((uint32_t)g_pot_faults << 8))
        ^ ((uint32_t)g_pot_total) ^ ((uint32_t)(g_pot_total >> 32))
        ^ ((uint32_t)g_pot_leg_l) ^ ((uint32_t)g_pot_leg_r)
        ^ ((uint32_t)g_pot_min_pos << 24) ^ ((uint32_t)g_pot_max_pos << 16);
    if (hash == g_pot_info_hash) {
        return;
    }
    g_pot_info_hash = hash;
    lcr_lcd_fill_rect(0U, 22U, 128U, 90U, MANUAL_BG);
    char line[24];
    char val[24];
    if (g_pot_valid != 0U) {
        format_ohms(g_pot_total, val);
        build_labeled(line, LCR_TR(STR_MANUAL_TOTAL), val);
        text_at(4U, 28U, line, MANUAL_FG);
        format_ohms(g_pot_leg_l, val);
        build_labeled(line, LCR_TR(STR_L), val);
        text_at(4U, 42U, line, MANUAL_FG);
        format_ohms(g_pot_leg_r, val);
        build_labeled(line, LCR_TR(STR_MANUAL_R), val);
        text_at(4U, 56U, line, MANUAL_FG);
        char pbuf[12];
        uint8_t n = 0U;
        line[0] = '\0';
        append_str(line, &n, "W", 21U);
        char pin[3];
        pin[0] = (char)('1' + g_pot_wiper);
        pin[1] = '\0';
        append_str(line, &n, pin, 21U);
        append_str(line, &n, " ", 21U);
        uint8_t k = format_u32(pbuf, (uint32_t)g_pot_pos);
        pbuf[k++] = '%';
        pbuf[k] = '\0';
        append_str(line, &n, pbuf, 21U);
        char pline[24];
        build_labeled(pline, LCR_TR(STR_MANUAL_POS), line);
        text_at(4U, 70U, pline, MANUAL_FG);
        line[0] = '\0';
        n = 0U;
        append_str(line, &n, LCR_TR(STR_POT_SPAN_LABEL), 21U);
        append_str(line, &n, " ", 21U);
        k = format_u32(pbuf, (uint32_t)g_pot_min_pos);
        pbuf[k++] = '-';
        k += format_u32(pbuf + k, (uint32_t)g_pot_max_pos);
        pbuf[k++] = '%';
        pbuf[k] = '\0';
        append_str(line, &n, pbuf, 21U);
        text_at(4U, 84U, line, MANUAL_FG);
    } else {
        text_at(4U, 28U, LCR_TR(STR_MANUAL_TOTAL), MANUAL_DIM);
        text_at(4U, 42U, LCR_TR(STR_L), MANUAL_DIM);
        text_at(4U, 56U, LCR_TR(STR_MANUAL_R), MANUAL_DIM);
        text_at(4U, 70U, LCR_TR(STR_MANUAL_POS), MANUAL_DIM);
    }
    uint8_t n = 0U;
    line[0] = '\0';
    char fbuf[12];
    append_str(line, &n, LCR_TR(STR_POT_TRACK_LABEL), 21U);
    append_str(line, &n, " ", 21U);
    append_str(line, &n, pot_status_text(), 21U);
    append_str(line, &n, " ", 21U);
    append_str(line, &n, LCR_TR(STR_IR_ERRORS), 21U);
    append_str(line, &n, " ", 21U);
    uint32_t faults = (g_pot_faults > 99U) ? 99UL : (uint32_t)g_pot_faults;
    format_u32(fbuf, faults);
    append_str(line, &n, fbuf, 21U);
    text_at(4U, 98U, line, MANUAL_FG);
}

static void pot_screen_update(void)
{
    if (g_info_page != 0U) {
        pot_info_screen_update();
        return;
    }
    uint8_t valid = (g_pot_valid != 0U) ? 1U : 0U;
    uint8_t wiper = g_pot_wiper;
    uint8_t ea = g_pot_end_a;
    uint8_t eb = g_pot_end_b;
    bool bg_changed = (g_pot_bg_valid == 0U) || (g_pot_drawn_valid != valid)
        || (valid != 0U && (g_pot_drawn_wiper != wiper
                            || g_pot_drawn_ea != ea || g_pot_drawn_eb != eb));
    if (bg_changed) {
        ui_draw_pot_backdrop(valid, wiper, ea, eb);
        draw_badge();
        text_centered(114U, LCR_TR(STR_HOLD_INFO_HINT), MANUAL_FG);
        g_pot_bg_valid = 1U;
        g_pot_drawn_valid = valid;
        g_pot_drawn_wiper = wiper;
        g_pot_drawn_ea = ea;
        g_pot_drawn_eb = eb;
        for (uint8_t i = 0U; i < 4U; ++i) {
            g_pot_lines[i][0] = '\0';
        }
    }
    char line[24];
    char val[24];
    if (valid == 0U) {
        text_copy(line, LCR_TR(STR_MANUAL_OPEN), sizeof(line));
        patch_centered_row(g_pot_lines[0], sizeof(g_pot_lines[0]), line, 84U, MANUAL_DIM);
        return;
    }
    format_ohms(g_pot_total, val);
    build_labeled(line, LCR_TR(STR_MANUAL_TOTAL), val);
    patch_field(g_pot_lines[0], sizeof(g_pot_lines[0]), line, 4U, 60U, 120U);
    uint8_t n = 0U;
    line[0] = '\0';
    append_str(line, &n, "W", 21U);
    char pin[3];
    pin[0] = (char)('1' + g_pot_wiper);
    pin[1] = '\0';
    append_str(line, &n, pin, 21U);
    append_str(line, &n, " ", 21U);
    char pbuf[12];
    uint8_t k = format_u32(pbuf, (uint32_t)g_pot_pos);
    pbuf[k++] = '%';
    pbuf[k] = '\0';
    append_str(line, &n, pbuf, 21U);
    append_str(line, &n, " ", 21U);
    append_str(line, &n, pot_status_text(), 21U);
    char pline[24];
    build_labeled(pline, LCR_TR(STR_MANUAL_POS), line);
    patch_field(g_pot_lines[1], sizeof(g_pot_lines[1]), pline, 4U, 73U, 120U);
    format_ohms(g_pot_leg_l, val);
    build_labeled(line, LCR_TR(STR_L), val);
    patch_field(g_pot_lines[2], sizeof(g_pot_lines[2]), line, 4U, 86U, 120U);
    format_ohms(g_pot_leg_r, val);
    build_labeled(line, LCR_TR(STR_MANUAL_R), val);
    patch_field(g_pot_lines[3], sizeof(g_pot_lines[3]), line, 4U, 99U, 120U);
}

/* -------------------- DHT screen updates -------------------- */

static void dht_info_screen_update(void)
{
    if (g_info_bg_valid == 0U) {
        ui_draw_manual_info_backdrop(LCR_TR(STR_DHT_INFO_TITLE),
                                     LCR_TR(STR_ZENER_BACK_HINT));
        draw_badge();
        g_info_bg_valid = 1U;
        g_dht_info_hash = 0U;
    }
    uint32_t hash = ((uint32_t)g_dht_type | ((uint32_t)g_dht_detected << 8)
        | ((uint32_t)g_dht_pinout.vdd << 12) | ((uint32_t)g_dht_pinout.data << 14)
        | ((uint32_t)g_dht_pinout.gnd << 16)
        | ((uint32_t)g_dht_have_raw << 18) | ((uint32_t)g_dht_checksum_ok << 19)
        | ((uint32_t)g_dht_last_status << 20) | (g_dht_frames << 8))
        ^ g_dht_errors ^ ((uint32_t)g_dht_raw[0]) ^ ((uint32_t)g_dht_raw[1] << 8)
        ^ ((uint32_t)g_dht_raw[2] << 16) ^ ((uint32_t)g_dht_raw[3] << 24)
        ^ ((uint32_t)g_dht_raw[4]);
    if (hash == g_dht_info_hash) {
        return;
    }
    g_dht_info_hash = hash;
    lcr_lcd_fill_rect(0U, 22U, 128U, 90U, MANUAL_BG);
    char line[24];
    char val[24];
    uint8_t n = 0U;

    const char *type_s = "--";
    if (g_dht_type == DHT_TYPE_DHT11) {
        type_s = LCR_TR(STR_TEST_DHT11);
    } else if (g_dht_type == DHT_TYPE_DHT22) {
        type_s = LCR_TR(STR_TEST_DHT22);
    }
    build_labeled(line, LCR_TR(STR_DHT_TYPE_LABEL), type_s);
    text_at(4U, 28U, line, MANUAL_FG);

    line[0] = '\0';
    n = 0U;
    append_str(line, &n, LCR_TR(STR_DHT_PINS_LABEL), 21U);
    append_str(line, &n, " ", 21U);
    if (g_dht_detected != 0U) {
        for (uint8_t role = 0U; role < 3U; ++role) {
            if (role != 0U) {
                append_str(line, &n, " ", 21U);
            }
            char pin[3];
            pin[0] = (char)('1' + role);
            pin[1] = (char)((role == g_dht_pinout.vdd) ? 'V'
                          : (role == g_dht_pinout.data) ? 'D' : 'G');
            pin[2] = '\0';
            append_str(line, &n, pin, 21U);
        }
    } else {
        append_str(line, &n, "--", 21U);
    }
    text_at(4U, 42U, line, MANUAL_FG);

    line[0] = '\0';
    n = 0U;
    append_str(line, &n, LCR_TR(STR_DHT_RAW_LABEL), 21U);
    append_str(line, &n, " ", 21U);
    if (g_dht_have_raw != 0U) {
        static const char hex[] = "0123456789ABCDEF";
        for (uint8_t i = 0U; i < 5U; ++i) {
            line[n++] = hex[(g_dht_raw[i] >> 4) & 0x0fU];
            line[n++] = hex[g_dht_raw[i] & 0x0fU];
        }
        line[n] = '\0';
    } else {
        append_str(line, &n, "--", 21U);
    }
    text_at(4U, 56U, line, MANUAL_FG);

    line[0] = '\0';
    n = 0U;
    append_str(line, &n, LCR_TR(STR_DHT_CHECK_LABEL), 21U);
    append_str(line, &n, " ", 21U);
    if (g_dht_have_raw == 0U) {
        append_str(line, &n, "--", 21U);
    } else {
        append_str(line, &n, LCR_TR(g_dht_checksum_ok ? STR_STATUS_OK : STR_STATUS_ERR), 21U);
    }
    text_at(4U, 70U, line, MANUAL_FG);

    line[0] = '\0';
    n = 0U;
    append_str(line, &n, LCR_TR(STR_DHT_FRAMES_ERR), 21U);
    append_str(line, &n, " ", 21U);
    format_u32(val, g_dht_frames);
    append_str(line, &n, val, 21U);
    append_str(line, &n, "/", 21U);
    format_u32(val, g_dht_errors);
    append_str(line, &n, val, 21U);
    text_at(4U, 84U, line, MANUAL_FG);

    line[0] = '\0';
    n = 0U;
    append_str(line, &n, LCR_TR(STR_DHT_LAST_LABEL), 21U);
    append_str(line, &n, " ", 21U);
    const char *last_s = "--";
    if (g_dht_last_status == 0U) {
        last_s = LCR_TR(STR_STATUS_OK);
    } else if (g_dht_last_status == 1U) {
        last_s = LCR_TR(STR_DHT_NO_RESP);
    } else if (g_dht_last_status == 2U) {
        last_s = LCR_TR(STR_DHT_CHECKSUM);
    } else if (g_dht_last_status == 3U) {
        last_s = LCR_TR(STR_DHT_BAD_DATA);
    }
    append_str(line, &n, last_s, 21U);
    text_at(4U, 98U, line, MANUAL_FG);
}

static void dht_screen_update(void)
{
    if (g_info_page != 0U) {
        dht_info_screen_update();
        return;
    }
    bool bg_changed = (g_dht_bg_valid == 0U)
        || (g_dht_drawn_type != g_dht_type)
        || (g_dht_drawn_detected != g_dht_detected)
        || ((g_dht_detected != 0U)
            && !dht_mapping_equal(&g_dht_drawn_pinout, &g_dht_pinout));
    if (bg_changed) {
        ui_draw_dht_background(g_dht_type, g_dht_detected,
                               g_dht_pinout.vdd, g_dht_pinout.data, g_dht_pinout.gnd);
        g_dht_bg_valid = 1U;
        g_dht_drawn_type = g_dht_type;
        g_dht_drawn_detected = g_dht_detected;
        g_dht_drawn_pinout = g_dht_pinout;
        g_dht_drawn_state = 0U;
        g_dht_drawn_recheck = 0xffU;
        g_dht_drawn_hum[0] = '\0';
        g_dht_drawn_temp[0] = '\0';
        draw_badge();
    }
    uint8_t state;
    if (g_dht_status == DHT_DETECTING_STATUS) {
        state = 1U;
    } else if (g_dht_status != 0U || g_dht_type == DHT_TYPE_UNKNOWN) {
        state = 2U;
    } else {
        state = 3U;
    }
    if (g_dht_drawn_state != state) {
        lcr_lcd_fill_rect(0U, 74U, 128U, 36U, MANUAL_BG);
        g_dht_drawn_state = state;
        g_dht_drawn_hum[0] = '\0';
        g_dht_drawn_temp[0] = '\0';
        if (state == 1U) {
            text_centered(86U, LCR_TR(STR_DHT_DETECTING), MANUAL_DIM);
        } else if (state == 2U) {
            text_id_t err = (g_dht_status == 2U) ? STR_DHT_CHECKSUM : STR_DHT_NO_RESP;
            text_centered(86U, LCR_TR(err), MANUAL_FG);
        } else {
            text_at(4U, 80U, LCR_TR(STR_DHT_HUMIDITY), MANUAL_DIM);
            text_at(4U, 95U, LCR_TR(STR_DHT_TEMP), MANUAL_DIM);
        }
    }
    bool recheck = (g_dht_status == (uint8_t)DHT_TIMEOUT);
    uint8_t recheck_code = (uint8_t)(recheck ? 1U : 0U);
    if (g_dht_drawn_recheck != recheck_code) {
        lcr_lcd_fill_rect(0U, 112U, 128U, 15U, MANUAL_BG);
        text_centered(114U, LCR_TR(recheck ? STR_DHT_RECHECK_HINT : STR_HOLD_INFO_HINT),
                      MANUAL_FG);
        g_dht_drawn_recheck = recheck_code;
    }
    if (state != 3U) {
        return;
    }
    char num[12];
    char val[12];
    uint8_t n = 0U;
    val[0] = '\0';
    format_tenths((int32_t)g_dht_humi_tenths, num);
    append_str(val, &n, num, 11U);
    append_str(val, &n, "%", 11U);
    if (!text_same(g_dht_drawn_hum, val)) {
        lcr_lcd_fill_rect(64U, 80U, 64U, 12U, MANUAL_BG);
        text_at(68U, 80U, val, MANUAL_FG);
        text_copy(g_dht_drawn_hum, val, sizeof(g_dht_drawn_hum));
    }
    n = 0U;
    val[0] = '\0';
    format_tenths(g_dht_temp_tenths, num);
    append_str(val, &n, num, 11U);
    append_str(val, &n, "C", 11U);
    if (!text_same(g_dht_drawn_temp, val)) {
        lcr_lcd_fill_rect(64U, 95U, 64U, 12U, MANUAL_BG);
        text_at(68U, 95U, val, MANUAL_FG);
        text_copy(g_dht_drawn_temp, val, sizeof(g_dht_drawn_temp));
    }
}

static void refresh_screen(void)
{
    if (!g_active) {
        return;
    }
    if (mode_is_dht(g_mode)) {
        dht_screen_update();
    } else if (g_mode == (uint8_t)SETTINGS_TEST_POT) {
        pot_screen_update();
    } else {
        resistance_screen_update();
    }
}

static void service_dht(uint32_t now)
{
    if ((int32_t)(now - g_next_tick) < 0) {
        return;
    }
    if (g_dht_detected == 0U) {
        if (g_dht_finished != 0U) {
            return;
        }
        if (g_dht_off_pending != 0U) {
            g_dht_off_pending = 0U;
            dht_power_candidate(now);
            return;
        }
        uint8_t bytes[5];
        dht_status_t st = DHT_TIMEOUT;
        bool ok = dht_read(bytes, &st, g_dht_try_strong != 0U);
        if (ok || st == DHT_CHECKSUM) {
            g_dht_last_pinout = g_dht_pinout;
            g_dht_last_valid = 1U;
            g_dht_detected = 1U;
            g_dht_lock_strong = g_dht_try_strong;
            dht_save_raw(bytes, ok);
            if (ok) {
                if (dht_update_values(bytes)) {
                    g_dht_status = 0U;
                    g_dht_last_status = 0U;
                    ++g_dht_frames;
                } else {
                    g_dht_status = 2U;
                    g_dht_last_status = 3U;
                    ++g_dht_errors;
                }
            } else {
                g_dht_status = 2U;
                g_dht_last_status = 2U;
                ++g_dht_errors;
            }
            g_next_tick = board_tick_5ms() + dht_period_ticks();
            refresh_screen();
            return;
        }
        if (g_dht_candidate_tries == 0U) {
            g_dht_candidate_tries = 1U;
            g_dht_try_strong = 1U; /* retry with sense pin pull-up too */
            g_next_tick = board_tick_5ms() + DHT_RETRY_TICKS;
            return;
        }
        g_dht_candidate_tries = 0U;
        g_dht_try_strong = 0U;
        dht_power_off();
        g_dht_powered = 0U;
        if (g_dht_detect_step < 255U) {
            ++g_dht_detect_step;
        }
        dht_pinout_t dummy;
        if (!dht_step_mapping(g_dht_detect_step, &dummy)) {
            g_dht_finished = 1U;
            g_dht_status = (uint8_t)DHT_TIMEOUT;
            g_dht_last_status = 1U;
            ++g_dht_errors;
            refresh_screen();
            return;
        }
        g_dht_off_pending = 1U;
        g_next_tick = board_tick_5ms() + DHT_OFF_TICKS;
        return;
    }

    uint8_t bytes[5];
    dht_status_t st = DHT_TIMEOUT;
    bool ok = dht_read(bytes, &st, g_dht_lock_strong != 0U);
    if (ok) {
        dht_save_raw(bytes, true);
        if (dht_update_values(bytes)) {
            g_dht_status = 0U;
            g_dht_last_status = 0U;
            ++g_dht_frames;
        } else {
            g_dht_status = 2U;
            g_dht_last_status = 3U;
            ++g_dht_errors;
        }
    } else if (st == DHT_CHECKSUM) {
        dht_save_raw(bytes, false);
        g_dht_status = 2U;
        g_dht_last_status = 2U;
        ++g_dht_errors;
    } else {
        g_dht_status = 1U;
        g_dht_last_status = 1U;
        ++g_dht_errors;
    }
    g_next_tick = board_tick_5ms() + dht_period_ticks();
    refresh_screen();
}

/* -------------------- Manual mode lifecycle -------------------- */

static void reset_screen_state(void)
{
    g_res_bg_valid = 0U;
    g_res_drawn_value[0] = '\0';
    g_res_drawn_status[0] = '\0';
    g_dht_bg_valid = 0U;
    g_dht_drawn_state = 0U;
    g_dht_drawn_recheck = 0xffU;
    g_dht_drawn_hum[0] = '\0';
    g_dht_drawn_temp[0] = '\0';
    g_pot_bg_valid = 0U;
    for (uint8_t i = 0U; i < 4U; ++i) {
        g_pot_lines[i][0] = '\0';
    }
    g_info_bg_valid = 0U;
    g_pot_info_hash = 0U;
    g_dht_info_hash = 0U;
}

static void activate(uint8_t mode, uint32_t now)
{
    g_mode = mode;
    g_active = 1U;
    g_hold = 0U;
    g_redraw = 0U;
    g_info_page = 0U;
    g_pair_step = PAIR_COUNT;
    g_res_valid = 0U;
    g_res_deci = 0ULL;
    g_pot_valid = 0U;
    g_pot_track_status = 0U;
    g_pot_faults = 0U;
    g_pot_min_pos = 0xffU;
    g_pot_max_pos = 0U;
    g_dht_frames = 0UL;
    g_dht_errors = 0UL;
    g_dht_have_raw = 0U;
    g_dht_checksum_ok = 0U;
    g_dht_last_status = 4U;
    g_dht_lock_strong = 0U;
    g_dht_try_strong = 0U;
    reset_accumulator();
    reset_screen_state();
    lcr_buzzer_hold(false);
    frontend_enable();
    lcr_delay_ms(5U);
    if (mode_is_dht(mode)) {
        g_dht_powered = 0U;
        dht_begin_detection(now);
    } else {
        g_dht_powered = 0U;
        probe_configure(0x1000U);
        g_next_tick = now;
    }
    refresh_screen();
}

void manual_stop(void)
{
    if (g_active == 0U) {
        return;
    }
    lcr_buzzer_hold(false);
    if (g_dht_powered != 0U) {
        dht_power_off();
        g_dht_powered = 0U;
    }
    g_dht_type = DHT_TYPE_UNKNOWN;
    g_dht_detected = 0U;
    g_dht_detect_step = 0U;
    g_dht_off_pending = 0U;
    g_dht_finished = 0U;
    g_dht_bg_valid = 0U;
    frontend_release();
    g_active = 0U;
    g_mode = (uint8_t)SETTINGS_TEST_AUTO;
    g_hold = 0U;
    g_redraw = 0U;
    g_info_page = 0U;
    g_pair_step = PAIR_COUNT;
    reset_accumulator();
}

void manual_request_redraw(void)
{
    g_redraw = 1U;
}

bool manual_handle_mode_short(void)
{
    if (g_active == 0U) {
        return false;
    }
    if (!(mode_is_dht(g_mode) || g_mode == (uint8_t)SETTINGS_TEST_POT)) {
        return false;
    }
    g_info_page = (g_info_page != 0U) ? 0U : 1U;
    g_dht_bg_valid = 0U;
    g_pot_bg_valid = 0U;
    g_res_bg_valid = 0U;
    g_info_bg_valid = 0U;
    g_redraw = 1U;
    return true;
}

void manual_toggle_hold(void)
{
    if (g_active == 0U) {
        return;
    }
    uint32_t now = board_tick_5ms();
    if (mode_is_dht(g_mode) && g_hold == 0U
        && g_dht_status == (uint8_t)DHT_TIMEOUT) {
        frontend_enable();
        lcr_delay_ms(5U);
        g_dht_powered = 0U;
        dht_begin_detection(now);
        refresh_screen();
        return;
    }
    g_hold = (g_hold != 0U) ? 0U : 1U;
    if (g_hold != 0U) {
        lcr_buzzer_hold(false);
        if (mode_is_dht(g_mode) && g_dht_powered != 0U) {
            dht_power_off();
            g_dht_powered = 0U;
        }
        frontend_release();
    } else {
        reset_accumulator();
        g_pair_step = PAIR_COUNT;
        frontend_enable();
        lcr_delay_ms(5U);
        if (mode_is_dht(g_mode)) {
            g_dht_powered = 0U;
            dht_begin_detection(now);
        } else {
            probe_configure(0x1000U);
            g_next_tick = now;
        }
    }
    draw_badge();
    refresh_screen();
}

bool manual_mode_selected(void)
{
    return settings_const()->test_mode != (uint8_t)SETTINGS_TEST_AUTO;
}

void manual_service(uint32_t now)
{
    if (!manual_mode_selected()) {
        manual_stop();
        return;
    }
    uint8_t mode = settings_const()->test_mode;
    if (mode >= (uint8_t)SETTINGS_TEST_COUNT) {
        mode = (uint8_t)SETTINGS_TEST_AUTO;
    }
    if (g_active == 0U || g_mode != mode) {
        manual_stop();
        activate(mode, now);
    }
    if (g_redraw != 0U) {
        g_redraw = 0U;
        refresh_screen();
    }
    if (g_hold != 0U) {
        return;
    }
    if (mode_is_dht(mode)) {
        service_dht(now);
        return;
    }
    if (g_pair_step >= PAIR_COUNT) {
        if ((int32_t)(now - g_next_tick) < 0) {
            return;
        }
        if (input_test_pressed()) {
            return;
        }
        g_pair_step = 0U;
    }
    uint8_t idx = g_pair_step;
    if (idx == 0U) {
        for (uint8_t i = 0U; i < PAIR_COUNT; ++i) {
            g_pairs.valid[i] = 0U;
        }
    }
    uint32_t value = 0UL;
    uint8_t flag = 0U;
    measure_cancel_reset();
    bool ok = measure_manual_resistance(kPairR0[idx], kPairR1[idx], kPairR2[idx],
                                        &value, &flag);
    if (measure_cancelled()) {
        measure_cancel_reset();
        g_pair_step = PAIR_COUNT;
        reset_accumulator();
        probe_configure(0x1000U);
        g_next_tick = board_tick_5ms() + 2U;
        return;
    }
    if (ok) {
        g_pairs.valid[idx] = 1U;
        g_pairs.value[idx] = value;
        g_pairs.flag[idx] = flag;
    }
    ++g_pair_step;
    if (g_pair_step < PAIR_COUNT) {
        return;
    }
    g_pair_step = PAIR_COUNT;
    bool potentiometer = (mode == (uint8_t)SETTINGS_TEST_POT);
    manual_sample_t sample;
    parse_pairs(potentiometer, &sample);
    bool cleared = false;
    bool updated = accumulate_sample(potentiometer, &sample, &cleared);
    if (updated) {
        refresh_screen();
        if (mode == (uint8_t)SETTINGS_TEST_CONTINUITY) {
            bool continuity = (g_res_valid != 0U) && !cleared
                           && g_res_deci <= (uint64_t)settings_continuity_ohms() * 10ULL;
            lcr_buzzer_hold(continuity && settings_const()->buzzer_on != 0U);
        } else {
            lcr_buzzer_hold(false);
        }
    }
    g_next_tick = board_tick_5ms() + SCAN_PERIOD_TICKS;
}
