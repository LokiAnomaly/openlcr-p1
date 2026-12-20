/* Stock-compatible calibration primitives and persistent record handling.
 *
 * Stock startup (0x08003E60 -> load_persistent_record 0x080035C0) reads the
 * magic at 0x0800FFD0 and, if valid, copies the 16-byte payload at 0x0800FFD4
 * into RAM; otherwise it runs the interactive calibration wizard.  The
 * wizard waits until all three probe pairs are shorted, asks for removal of
 * the short, runs:
 *   calibrate_adc_scale (0x080041C4): ADC channel 0 doubled into live scale
 *                                     and payload +12;
 *   calibrate_timed_probe_path (0x080042EC) for pairs (2,1), (2,0), (1,0)
 *                                     into payload +8, +7, +6;
 * then saves the record.
 *
 * Our firmware never writes the protected page 0x0800FE00-0x08010000.  A
 * same-layout record is persisted on the safe page at 0x0800FC00 (below the
 * protected page); the official updater overwrites that page on every flash,
 * so a newly flashed image naturally asks for calibration once.  Unlike the
 * stock valid-record fast path (which omits restoring payload +12 to the live
 * scale), loading a record here also restores the recorded ADC scale.
 */
#include "calibration.h"

#include "adc.h"
#include "board.h"
#include "config.h"
#include "math.h"
#include "measure.h"
#include "probe.h"
#include "regs.h"
#include "storage.h"
#include "timing.h"

uint8_t g_cal_payload[16];
bool g_cal_valid;

static const uint16_t kCalDriveA[3] = {16U, 128U, 4U};     /* 0x0800EE50 */
static const uint16_t kCalDriveB[3] = {32U, 256U, 1024U}; /* 0x0800EE5C */
static const uint16_t kCalSense[3]  = {2U, 8U, 64U};      /* 0x0800EE68 */

#define CAL_DEFAULT_SCALE 4940U
#define CAL_SCALE_MIN     3000U
#define CAL_SCALE_MAX     7000U

#if !OPENLCR_FULL_FLASH
static bool read_record(uint32_t address)
{
    const volatile uint8_t *record = (const volatile uint8_t *)(uintptr_t)address;
    uint32_t magic = (uint32_t)record[0]
                   | ((uint32_t)record[1] << 8)
                   | ((uint32_t)record[2] << 16)
                   | ((uint32_t)record[3] << 24);
    if (magic != CAL_MAGIC) {
        return false;
    }
    uint16_t scale = (uint16_t)record[16]
                   | (uint16_t)((uint16_t)record[17] << 8);
    if (scale < CAL_SCALE_MIN || scale > CAL_SCALE_MAX) {
        return false;
    }
    for (uint32_t i = 0; i < 16UL; ++i) {
        g_cal_payload[i] = record[4U + i];
    }
    return true;
}

static void apply_recorded_scale(void)
{
    uint16_t scale = (uint16_t)g_cal_payload[12]
                   | (uint16_t)((uint16_t)g_cal_payload[13] << 8);
    if (scale >= CAL_SCALE_MIN && scale <= CAL_SCALE_MAX) {
        adc_set_scale(scale);
    }
}
#endif

void calibration_apply_defaults(void)
{
    for (uint32_t i = 0; i < 16UL; ++i) {
        g_cal_payload[i] = 0U;
    }
    g_cal_payload[12] = (uint8_t)(CAL_DEFAULT_SCALE & 0xffU);
    g_cal_payload[13] = (uint8_t)(CAL_DEFAULT_SCALE >> 8);
    adc_set_scale(CAL_DEFAULT_SCALE);
}

#if !OPENLCR_FULL_FLASH
bool calibration_load_read_only(void)
{
    if (read_record(CAL_RECORD_ADDR)) {
        g_cal_valid = true;
        apply_recorded_scale();
        return true;
    }
    if (read_record(CAL_SAFE_RECORD_ADDR)) {
        g_cal_valid = true;
        apply_recorded_scale();
        return true;
    }
    g_cal_valid = false;
    for (uint32_t i = 0; i < 16UL; ++i) {
        g_cal_payload[i] = 0U;
    }
    return false;
}
#else
bool calibration_load_read_only(void)
{
    /* Full-flash images own 0x0800FC00-0x08010000, so neither the stock
     * record at 0x0800FFD0 nor the safe-page record is available.  Start with
     * validated stock defaults in RAM (no forced boot prompt, no flash write). */
    calibration_apply_defaults();
    g_cal_valid = true;
    return true;
}
#endif

/* Stock 0x08007E00: one probe pair counts as shorted when both sampled roles
 * are strictly within +/-30 counts of half the current ADC scale. */
static bool pair_shorted(uint8_t role_a, uint8_t role_b)
{
    if (role_a > 2U || role_b > 2U) {
        return false;
    }
    probe_configure(0x1000U);
    probe_drive(kCalDriveA[role_a], true);
    probe_drive(kCalDriveA[role_b], false);
    uint16_t first = sample_probe_adc(kCalSense[role_a], 0U);
    uint16_t second = sample_probe_adc(kCalSense[role_b], 0U);
    uint32_t half = (uint32_t)(adc_get_scale() >> 1);
    if ((uint32_t)first + 30UL <= half) {
        return false;
    }
    if ((uint32_t)first >= half + 30UL) {
        return false;
    }
    if ((uint32_t)second + 30UL <= half) {
        return false;
    }
    if ((uint32_t)second >= half + 30UL) {
        return false;
    }
    return true;
}

/* Stock 0x0800242E: sum of the three pair checks (0 when all open, 3 when
 * all three probe lines are shorted together). */
uint8_t calibration_short_state(void)
{
    uint32_t count = 0UL;
    if (pair_shorted(0U, 1U)) {
        ++count;
    }
    if (pair_shorted(0U, 2U)) {
        ++count;
    }
    if (pair_shorted(1U, 2U)) {
        ++count;
    }
    return (uint8_t)count;
}

/* Stock 0x080041C4 calibrate_adc_scale, with plausibility validation. */
bool calibration_calibrate_adc_scale(uint8_t sample_count)
{
    uint8_t count = (sample_count != 0U) ? sample_count : 10U;
    uint16_t scaled = adc_average_scaled(0U, 12U, count);
    uint16_t new_scale = (uint16_t)(scaled << 1);
    if (new_scale < CAL_SCALE_MIN || new_scale > CAL_SCALE_MAX) {
        return false;
    }
    g_cal_payload[12] = (uint8_t)(new_scale & 0xffU);
    g_cal_payload[13] = (uint8_t)(new_scale >> 8);
    adc_set_scale(new_scale);

    discharge_and_check_probes();
    if (g_measure.class_id == (uint8_t)CLS_BATTERY) {
        return true;
    }

    /* Stock performs these probe sample/discharge phases with discarded
     * results; keep the same hardware side effects and final analog state. */
    for (uint32_t i = 0UL; i < 3UL; ++i) {
        probe_drive(kCalDriveA[i], true);
        probe_drive(kCalSense[i], false);
        (void)sample_probe_adc(kCalSense[i], 5U);
        probe_configure(kCalDriveA[i]);
        probe_configure(kCalSense[i]);
    }
    for (uint32_t i = 0UL; i < 3UL; ++i) {
        probe_drive(kCalDriveA[i], false);
        probe_drive(kCalSense[i], true);
        (void)sample_probe_adc(kCalSense[i], 5U);
        probe_configure(kCalDriveA[i]);
        probe_configure(kCalSense[i]);
    }
    probe_configure(0x1000U);
    return true;
}

/* Stock 0x080042EC calibrate_timed_probe_path. */
uint8_t calibration_calibrate_timed_probe_path(uint8_t role_a, uint8_t role_b)
{
    if (role_a > 2U || role_b > 2U) {
        return 0U;
    }
    discharge_and_check_probes();
    if (g_measure.class_id == (uint8_t)CLS_BATTERY) {
        return 0U;
    }
    probe_configure(0x0200U);
    g_measure.timing_flags |= 2U;
    g_measure.timing_flags |= 1U;
    g_measure.timing_capture = 0UL;
    g_measure.timing_timeout = 0U;
    configure_timed_probe_capture(role_a);

    probe_drive(kCalSense[role_b], false);
    probe_drive(kCalDriveB[role_a], true);
    RTC_CFG_A |= 1UL;
    TIM3_CR1 |= 1UL;

    uint32_t guard = 0UL;
    while ((g_measure.timing_flags & 1U) != 0U) {
        if (g_measure.timing_timeout > 9521U) {
            RTC_CFG_A &= ~1UL;
            TIM3_CR1 &= ~1UL;
            TIM3_DIER &= ~1UL;
            g_measure.timing_flags &= (uint8_t)~3U;
            return 0U;
        }
        if (++guard > 300000000UL) {
            RTC_CFG_A &= ~1UL;
            TIM3_CR1 &= ~1UL;
            TIM3_DIER &= ~1UL;
            g_measure.timing_flags &= (uint8_t)~3U;
            return 0U;
        }
    }

    discharge_and_check_probes();
    RTC_CFG_A &= ~1UL;
    TIM3_CR1 &= ~1UL;
    TIM3_DIER &= ~1UL;
    g_measure.timing_flags &= (uint8_t)~3U;

    uint32_t raw = ((uint32_t)g_measure.timing_timeout << 16)
                 | (uint32_t)(g_measure.timing_capture & 0xffffUL);
    if (raw > 4293943UL) {
        raw = udiv32(raw, 1000UL);
    }
    raw *= 680UL;
    uint32_t v = udiv32(raw, 4800UL);
    if (v < 1000UL) {
        v += udiv32(4000UL, v + 180UL);
        v += udiv32(v, 10UL);
        v -= 68UL;
    }
    if ((uint32_t)(v - 1000UL) < 3970UL) {
        v += udiv32(70200UL, 4970UL - v);
    }
    return (uint8_t)(v + 1UL);
}

/* Complete open-probe calibration.  Stock's short-connector wizard only
 * gates the open-probe step: no measurement of the shorted state enters the
 * persisted payload.  We validate every result and never persist an
 * implausible scale/offset (which could arise from an accidental short or a
 * missing probe connection). */
bool calibration_run_open_calibration(uint8_t sample_count)
{
    calibration_apply_defaults();
    if (!calibration_calibrate_adc_scale(sample_count)) {
        calibration_apply_defaults();
        return false;
    }
    probe_drive(0x0200U, false);
    uint8_t cal8 = calibration_calibrate_timed_probe_path(2U, 1U);
    if (cal8 == 0U || cal8 > 200U) {
        calibration_apply_defaults();
        return false;
    }
    probe_drive(0x0200U, false);
    uint8_t cal7 = calibration_calibrate_timed_probe_path(2U, 0U);
    if (cal7 == 0U || cal7 > 200U) {
        calibration_apply_defaults();
        return false;
    }
    probe_drive(0x0200U, false);
    uint8_t cal6 = calibration_calibrate_timed_probe_path(1U, 0U);
    if (cal6 == 0U || cal6 > 200U) {
        calibration_apply_defaults();
        return false;
    }
    g_cal_payload[8] = cal8;
    g_cal_payload[7] = cal7;
    g_cal_payload[6] = cal6;
    return true;
}

/* Persist the current calibration payload together with user settings on the
 * safe page.  storage.c owns all flash operations and the protected-page guard. */
bool calibration_save_safe_record(void)
{
    return storage_save_all();
}
