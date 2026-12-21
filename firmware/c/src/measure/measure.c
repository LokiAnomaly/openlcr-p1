/* Clean C port of the stock component acquisition and classification stages.
 * All scratch/result state is represented in measure_state_t; probe control
 * and ADC sampling go through probe.c/adc.c. No stock application code is
 * called and no flash programming routines are present here.
 */
#include "measure.h"
#include "adc.h"
#include "board.h"
#include "calibration.h"
#include "inputs.h"
#include "measure_extra.h"
#include "math.h"
#include "probe.h"
#include "regs.h"
#include "timing.h"

measure_state_t g_measure;

static uint8_t g_measure_cancel;

bool measure_cancel_poll(void)
{
    if (input_test_pressed()) {
        g_measure_cancel = 1U;
    }
    return g_measure_cancel != 0U;
}

bool measure_cancelled(void)
{
    return g_measure_cancel != 0U;
}

void measure_cancel_reset(void)
{
    g_measure_cancel = 0U;
}

static uint16_t scale_sub(uint16_t x)
{
    return math_sat_sub16(adc_get_scale(), x);
}

void measure_reset_scan_results(void)
{
    for (uint32_t i = 0; i < 6UL; ++i) {
        g_measure.res754[i] = 0;
        g_measure.res770[i] = 0;
    }
    for (uint32_t i = 0; i < 3UL; ++i) {
        g_measure.roles754[i] = 0;
        g_measure.roles770[i] = 0;
    }
    g_measure.counter754 = 0;
    for (uint32_t i = 0; i < 17UL; ++i) {
        g_measure.scratch[i] = 0;
    }
    g_measure.acc_update = 0;
    g_measure.ratio754 = 0;
    g_measure.ratio8 = 0;
    g_measure.ratio12 = 0;
    g_measure.max754 = 0;
    g_measure.max770 = 0;
}

void measure_reset_all_results(void)
{
    for (uint32_t i = 0; i < 6UL; ++i) {
        g_measure.res754[i] = 0;
        g_measure.res770[i] = 0;
        g_measure.diode_role9[i] = 0;
        g_measure.diode_role8[i] = 0;
        g_measure.diode_value[i] = 0;
    }
    for (uint32_t i = 0; i < 3UL; ++i) {
        g_measure.roles754[i] = 0;
        g_measure.roles770[i] = 0;
        g_measure.rl_value[i] = 0;
        g_measure.rl_role_r0[i] = 0;
        g_measure.rl_role_r1[i] = 0;
        g_measure.rl_flag[i] = 0;
    }
    g_measure.counter754 = 0;
    g_measure.diode_count = 0;
    g_measure.rl_count = 0;
    g_measure.rl_pin_cur = 0;
    g_measure.rl_pin_prev = 0;
    g_measure.timing_exponent = 0xf4U;
    g_measure.cg_value = 0;
    g_measure.loss_percent = 0;
    g_measure.esr_centiohm = 0;
    g_measure.ind_flags &= (uint8_t)~3U;
    g_measure.ind_value = 0;
    g_measure.ind_capture = 0;
    g_measure.ind_timeout = 0;
    g_measure.class_id = 0;
    g_measure.prev_class = 0;
    g_measure.flags = 0;
    g_measure.prev_flags = 0;
}

/* Timing table from stock 0x0800ED8C (45 u16 entries). */
static const uint16_t kTimingTable[45] = {
    23022, 21195, 19629, 18272, 17084, 16036, 15104, 14271, 13520, 12841,
    12224, 11660, 11143, 10668, 10229, 9822, 9445, 9093, 8765, 8458,
    8170, 7900, 7645, 7405, 7178, 6963, 6760, 6567, 6384, 6209,
    6043, 5885, 5733, 5589, 5450, 5318, 5191, 5069, 4952, 4839,
    4731, 4627, 4526, 4430, 4336,
};

/* Stock 0x08004740 timing scale/interpolation helper. */
static uint16_t timing_map(uint32_t value, uint32_t selector)
{
    if (selector != 1UL) {
        return 0;
    }
    uint32_t x = (value >= 300UL) ? (value - 300UL) : 0UL;
    uint32_t rem = 0;
    uint32_t q = udivmod32(x, 25UL, &rem);
    q &= 0xffUL;
    if (q > 43UL) {
        q = 43UL;
    }
    uint32_t a = kTimingTable[q];
    uint32_t b = kTimingTable[q + 1UL];
    int32_t slope = (int32_t)a - (int32_t)b;
    int32_t num = slope * (int32_t)(25UL - rem) + 12;
    int32_t interp = sdiv32(num, 25);
    return (uint16_t)((b + (uint32_t)interp) & 0xffffUL);
}

/* Stock 0x0800A690 bounded 16-bit mixing helper. */
static uint16_t bounded_mix(uint16_t r0, uint16_t r1, uint16_t r2)
{
    uint16_t r5 = r0;
    uint16_t delta = (uint16_t)(r0 - r1);
    uint8_t r7 = 0;
    uint8_t r6 = 0;
    uint16_t acc1 = delta;
    uint16_t acc2 = r2;
    uint16_t iter = 0;

    for (;;) {
        uint32_t a = (uint32_t)acc1 + (uint32_t)r7;
        uint8_t high_a = (uint8_t)((a >> 8) & 0xffUL);
        r7 = (uint8_t)a;
        acc1 = (uint16_t)(acc1 + high_a);

        uint32_t b = (uint32_t)acc2 + (uint32_t)r6;
        uint8_t high_b = (uint8_t)((b >> 8) & 0xffUL);
        r6 = (uint8_t)b;
        acc2 = (uint16_t)(acc2 + high_b + high_b);

        if (high_b > 234U) {
            return 0;
        }
        if (acc1 > r5) {
            return acc2;
        }
        uint16_t old_iter = iter;
        ++iter;
        if ((iter & 0x03ffU) == 0U && measure_cancel_poll()) {
            return 0;
        }
        if ((uint32_t)old_iter > 0xea60UL) {
            return 0;
        }
    }
}

void measurement_pair_timing(uint8_t r0, uint8_t r1, uint8_t r2)
{
    if (measure_cancel_poll()) {
        g_measure.acq_state = 3U;
        return;
    }
    g_measure.acq_state = 1;
    configure_probe_roles(r0, r1, r2);
    probe_timing_ramp_candidate(r0, r1);
    probe_timing_acquisition_candidate(r0, r1);
}

void probe_timing_ramp_candidate(uint8_t r0, uint8_t r1)
{
    if (g_measure.acq_state != 1U) {
        return;
    }
    if (measure_cancel_poll()) {
        g_measure.acq_state = 3U;
        return;
    }
    discharge_probes(true);
    if (measure_cancelled()) {
        g_measure.acq_state = 3U;
        return;
    }

    probe_pin_drive(16, false);
    probe_pin_drive(4, false);
    probe_pin_drive(10, false);
    uint16_t baseline = probe_pin_sample(14, 0);
    uint16_t iter = 0;
    const int32_t threshold = 300;
    int32_t diff = 0;

    for (;;) {
        if (measure_cancel_poll()) {
            g_measure.acq_state = 3U;
            return;
        }
        drive_probe_and_settle(PROBE_PIN(2), 10);
        lcr_delay_us(50);
        uint16_t sample = probe_pin_sample(14, 0);
        diff = (int32_t)sample - (int32_t)baseline;
        if (iter >= 125U && diff < 75) {
            g_measure.acq_state = 3;
            return;
        }
        if (diff > threshold) {
            break;
        }
        ++iter;
        if (iter >= 500U) {
            g_measure.acq_state = 3;
            return;
        }
    }
    if (diff <= threshold) {
        g_measure.acq_state = 3;
        return;
    }
    if (iter == 0U && diff > 1300) {
        g_measure.acq_state = 2U;
        return;
    }

    /* Stock runs the settle loop for i in 0..iter (iter+1 samples). */
    int32_t last = 0;
    for (uint16_t i = 0U; i <= iter; ++i) {
        if (measure_cancel_poll()) {
            g_measure.acq_state = 3U;
            return;
        }
        lcr_delay_ms(5);
        uint16_t s = probe_pin_sample(14, 0);
        last = (int32_t)s - (int32_t)baseline;
    }
    int32_t delta = diff - last;
    uint8_t ratio = 0;
    if (delta > 0) {
        /* Saturate instead of wrapping the 8-bit loss field: stock stored a
         * 0..1000 per-mille ratio in a byte, so differences above ~25 %
         * wrapped to small bogus values. */
        uint32_t scaled_ratio = udiv32((uint32_t)delta * 1000UL, (uint32_t)diff);
        ratio = (scaled_ratio > 255UL) ? 255U : (uint8_t)scaled_ratio;
    }
    if (delta > 200) {
        g_measure.acq_state = 3;
        return;
    }

    uint32_t value = (uint32_t)(iter + 1U) * timing_map((uint16_t)(diff + delta), 1U);
    int8_t exponent = -8;
    while (value > 100000UL) {
        value = udiv32(value, 10UL);
        ++exponent;
    }

    if (g_measure.cg_value < value) {
        g_measure.timing_role_r0 = r0;
        g_measure.timing_role_r1 = r1;
        g_measure.cg_value = value;
        g_measure.timing_exponent = (uint8_t)exponent;
        g_measure.loss_percent = ratio;
    }
    g_measure.class_id = (uint8_t)CLS_CAP;
    g_measure.acq_state = 4;
}

void probe_timing_acquisition_candidate(uint8_t r0, uint8_t r1)
{
    if (g_measure.acq_state != 2U) {
        return;
    }
    if (measure_cancel_poll()) {
        g_measure.acq_state = 3U;
        return;
    }
    discharge_probes(true);
    if (measure_cancelled()) {
        g_measure.acq_state = 3U;
        return;
    }

    probe_configure(0x0200U);
    g_measure.timing_flags |= 2U;
    g_measure.timing_flags |= 1U;
    g_measure.timing_capture = 0;
    g_measure.timing_timeout = 0;
    configure_timed_probe_capture(r0);

    probe_pin_drive(14, false);
    probe_pin_drive(10, true);
    RTC_CFG_A |= 1UL;
    TIM3_CR1 |= 1UL;

    /* timing_flags/timing_timeout are volatile: IRQ31 clears bit 0 on
     * comparator capture and IRQ16 increments the timeout on TIM3 updates.
     * Never let the compiler hoist these loads out of the polling loop. */
    uint32_t guard = 0UL;
    while ((g_measure.timing_flags & 1U) != 0U) {
        if (measure_cancel_poll()) {
            break;
        }
        if (g_measure.timing_timeout > 9521U) {
            break;
        }
        /* Defensive bound in case TIM3 update interrupts are unavailable. */
        if (++guard > 300000000UL) {
            break;
        }
    }
    if ((g_measure.timing_flags & 1U) != 0U) {
        /* Timeout: stop capture cleanly so a later stage cannot see stale
         * RTC/TIM3 state or a late comparator interrupt. */
        timing_capture_stop();
        g_measure.timing_flags &= (uint8_t)~3U;
        g_measure.acq_state = 3U;
        return;
    }

    discharge_probes(true);
    timing_capture_stop();
    g_measure.timing_flags &= (uint8_t)~2U;
    if (measure_cancelled()) {
        g_measure.acq_state = 3U;
        return;
    }

    int8_t exponent = -12;
    /* Stock stores the TIM3 overflow count in the high halfword (+22) and
     * the captured 16-bit counter in the low halfword (+20) of one u32. */
    uint32_t raw = ((uint32_t)g_measure.timing_timeout << 16)
                 | (g_measure.timing_capture & 0xffffUL);
    if (raw > 4293943UL) {
        raw = udiv32(raw, 1000UL);
        exponent = -9;
    }
    lcr_delay_ms(2);
    raw *= 680UL;
    lcr_delay_ms(2);

    uint32_t v = udiv32(raw, 4800UL);
    if (v < 1000UL) {
        v = v + udiv32(4000UL, v + 180UL);
        v = v + udiv32(v, 10UL);
        v = (v > 68UL) ? (v - 68UL) : 0UL;
    }
    if (v >= 1000UL && v < 4970UL) {
        v = v + udiv32(70200UL, 4970UL - v);
    }
    lcr_delay_ms(2U);

    if (exponent == -12) {
        bool have_cal = false;
        uint8_t cal = 62U;
        if ((r0 == 2U && r1 == 1U) || (r0 == 1U && r1 == 2U)) {
            cal = g_cal_payload[8];
            have_cal = true;
        } else if ((r0 == 2U && r1 == 0U) || (r0 == 0U && r1 == 2U)) {
            cal = g_cal_payload[7];
            have_cal = true;
        } else if ((r0 == 1U && r1 == 0U) || (r0 == 0U && r1 == 1U)) {
            cal = g_cal_payload[6];
            have_cal = true;
        }
        if (have_cal) {
            if ((uint32_t)cal < v) {
                v -= (uint32_t)cal;
            } else {
                v = 0;
            }
        }
    }

    if ((int32_t)v > 0) {
        if (g_measure.cg_value < v) {
            g_measure.timing_role_r0 = r0;
            g_measure.timing_role_r1 = r1;
            g_measure.cg_value = v;
            g_measure.timing_exponent = (uint8_t)exponent;
        }
        g_measure.class_id = (uint8_t)CLS_CAP;
    }
    lcr_delay_ms(2);
    g_measure.acq_state = 4;
}

void component_scan_pair(uint8_t r0, uint8_t r1, uint8_t r2)
{
    if (measure_cancel_poll()) {
        return;
    }
    g_measure.scan_stage = 0;
    configure_probe_roles(r0, r1, r2);
    pin_check_diagnostics();
    probe_classification_path_a();
    probe_ratio_classification_stage();
    probe_classification_path_b();
    rl_candidate_acquisition();
    g_measure.prev_class = g_measure.class_id;
    g_measure.prev_flags = g_measure.flags;
}

/* One complete automatic scan: six role permutations, then the three timed
 * capacitance probes only when no earlier stage identified the component. */
static void measure_scan_pass(void)
{
    static const uint8_t kPairOrder[6][3] = {
        {2, 0, 1}, {0, 2, 1}, {1, 0, 2},
        {0, 1, 2}, {2, 1, 0}, {1, 2, 0}
    };
    g_measure.class_id = 0;
    measure_reset_scan_results();
    for (uint8_t i = 0U; i < 6U; ++i) {
        component_scan_pair(kPairOrder[i][0], kPairOrder[i][1], kPairOrder[i][2]);
        if (measure_cancelled()) {
            return;
        }
    }
    if (g_measure.class_id == 0U) {
        measurement_pair_timing(2, 1, 0);
        if (!measure_cancelled()) {
            measurement_pair_timing(2, 0, 1);
        }
        if (!measure_cancelled()) {
            measurement_pair_timing(1, 0, 2);
        }
    }
}

void measure_component_scan(void)
{
    if (measure_cancelled()) {
        return;
    }
    /* Always start from a discharged frontend and a short settle window.
     * Residual charge from a previously measured capacitor or from handling
     * can otherwise create a false RC timing hit on the first scan. */
    discharge_probes(true);
    if (measure_cancelled()) {
        return;
    }
    lcr_delay_ms(2U);
    measure_scan_pass();
    if (measure_cancelled()) {
        return;
    }

    if (g_measure.class_id == (uint8_t)CLS_CAP) {
        /* Capacitor results get one confirmation pass.  A contact that was
         * still settling can make a high-value resistor look like a small
         * capacitance on the first try; a fresh pass returns RL for the
         * resistor while a real capacitor remains CLS_CAP (second result is
         * used for slightly better consistency).  If the confirmation pass
         * cannot classify anything, keep the first result rather than
         * turning a valid reading into "unknown". */
        measure_state_t first = g_measure;
        measure_reset_all_results();
        discharge_probes(true);
        lcr_delay_ms(5U);
        if (!measure_cancelled()) {
            measure_scan_pass();
        }
        if (measure_cancelled()) {
            return;
        }
        if (g_measure.class_id == 0U) {
            g_measure = first;
        }
    }
}

static void probe_pulse(uint16_t code, bool high, uint32_t delay_ms)
{
    probe_drive(code, high);
    lcr_delay_ms(delay_ms);
    probe_configure(code);
}

static void set_roles_path_a(uint8_t roles[3])
{
    roles[0] = g_probe_roles.role_r2; /* +24 = role+7 */
    roles[1] = g_probe_roles.role_r0; /* +25 = role+9 */
    roles[2] = g_probe_roles.role_r1; /* +26 = role+8 */
}

void probe_classification_path_a(void)
{
    if (measure_cancel_poll()) {
        g_measure.scan_stage = 6U;
        return;
    }
    if (g_measure.scan_stage != 1U) {
        return;
    }

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(2, false);
    probe_pin_drive(6, false);
    SCR(14) = probe_pin_sample(14, 10);
    SCR(20) = probe_pin_sample(12, 0);
    probe_pin_drive(6, true);
    SCR(16) = probe_pin_sample(14, 10);

    if (SCR(16) > (uint16_t)(SCR(14) + 599U)) {
        /* first block: 0x20000754 */
        probe_configure(0x1000U);
        probe_pin_drive(4, true);
        probe_pin_drive(14, false);
        probe_pin_drive(6, true);
        uint16_t s = probe_pin_sample(12, 10);
        SCR(16) = s;
        g_measure.class_id = (uint8_t)CLS_FET;
        g_measure.flags = (s <= 3911U) ? 0x68U : 0x62U;
        g_measure.res754[1] = SCR(14);                      /* +4 */
        g_measure.res754[5] = math_sat_sub16(SCR(14), SCR(20));     /* +20 */
        g_measure.res754[2] = udiv32(10000UL * SCR(14), 7120UL); /* +8 */
        set_roles_path_a(g_measure.roles754);

        probe_configure(0x1000U);
        probe_pin_drive(16, true);
        probe_pin_drive(8, false);
        probe_pin_drive(6, false);
        SCR(16) = probe_pin_sample(12, 0);
        g_measure.res754[3] = math_sat_sub16(probe_pin_sample(14, 10), SCR(16));

        if ((g_measure.flags & 0x08U) != 0U) {
            uint16_t ret = bounded_mix((uint16_t)g_measure.res754[3],
                                       (uint16_t)g_measure.res754[5],
                                       (uint16_t)g_measure.res754[2]);
            if (ret == 0U) {
                g_measure.res754[1] = 0;
                g_measure.scan_stage = 6U;
                return;
            }
            probe_configure(0x1000U);
            probe_pin_drive(16, true);
            probe_pin_drive(14, false);
            probe_pin_drive(6, false);
            uint16_t r4 = probe_pin_sample(14, 10);
            SCR(16) = r4;
            probe_configure(0x0200U);
            uint16_t r2 = (uint16_t)udiv32(10000UL * r4, 183UL);
            g_measure.res754[1] = bounded_mix((uint16_t)g_measure.res754[3], r4, r2);
            g_measure.scan_stage = 6U;
            return;
        }

        probe_configure(0x1000U);
        probe_pin_drive(4, true);
        probe_pin_drive(14, false);
        probe_pin_drive(12, false);
        SCR(8) = probe_pin_sample(16, 5);
        SCR(30) = scale_sub(SCR(8));
        SCR(16) = probe_pin_sample(12, 0);
        uint16_t denom = SCR(30);
        g_measure.res754[1] = (denom != 0U)
            ? (uint16_t)(udiv32(7120UL * math_sat_sub16(SCR(8), SCR(16)), denom))
            : 0U;
        g_measure.scan_stage = 6U;
        return;
    }

    /* second block: 0x20000770 */
    probe_configure(0x1000U);
    probe_pin_drive(4, true);
    probe_pin_drive(14, false);
    probe_pin_drive(6, true);
    SCR(6) = probe_pin_sample(16, 10);
    SCR(20) = probe_pin_sample(12, 0);
    probe_pin_drive(6, false);
    SCR(8) = probe_pin_sample(14, 10);
    SCR(10) = probe_pin_sample(16, 0);
    if (!(SCR(6) > (uint16_t)(SCR(8) + 650U)
          && SCR(6) > (uint16_t)(SCR(10) + 100U))) {
        g_measure.scan_stage = 3U;
        return;
    }

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(6, false);
    uint16_t s = probe_pin_sample(12, 10);
    SCR(22) = s;
    g_measure.class_id = (uint8_t)CLS_FET;
    g_measure.flags = (s >= 977U) ? 0x58U : 0x52U;
    g_measure.res770[5] = math_sat_sub16(SCR(20), SCR(6));            /* +20 */
    g_measure.res770[2] = (uint16_t)udiv32(10000UL * scale_sub(SCR(6)), 7120UL); /* +8 */
    set_roles_path_a(g_measure.roles770);

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(10, true);
    probe_pin_drive(14, false);
    probe_pin_drive(6, true);
    SCR(16) = probe_pin_sample(16, 0);
    g_measure.res770[3] = math_sat_sub16(probe_pin_sample(12, 10), SCR(16));

    if ((g_measure.flags & 0x08U) != 0U) {
        uint16_t ret = bounded_mix((uint16_t)g_measure.res770[3],
                                   (uint16_t)g_measure.res770[5],
                                   (uint16_t)g_measure.res770[2]);
        if (ret == 0U) {
            g_measure.res770[1] = 0;
            g_measure.scan_stage = 6U;
            return;
        }
        probe_configure(0x1000U);
        probe_pin_drive(16, true);
        probe_pin_drive(14, false);
        probe_pin_drive(6, true);
        SCR(10) = scale_sub(probe_pin_sample(16, 10));
        probe_configure(0x0200U);
        uint16_t r4 = SCR(10);
        uint16_t r2 = (uint16_t)udiv32(10000UL * r4, 183UL);
        g_measure.res770[1] = bounded_mix((uint16_t)g_measure.res770[3], r4, r2);
        g_measure.scan_stage = 6U;
        return;
    }

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(12, true);
    probe_pin_drive(4, false);
    probe_pin_drive(0, false);
    SCR(8) = probe_pin_sample(16, 5);
    SCR(14) = probe_pin_sample(14, 0);
    g_measure.res770[1] = (SCR(14) != 0U)
        ? (uint16_t)udiv32(7120UL * math_sat_sub16(SCR(8), SCR(14)), SCR(14))
        : 0U;
    g_measure.scan_stage = 6U;
}

void probe_classification_path_b(void)
{
    if (measure_cancel_poll()) {
        g_measure.scan_stage = 6U;
        return;
    }
    if (g_measure.scan_stage == 5U || g_measure.scan_stage == 6U) {
        return;
    }
    g_measure.scan_stage = 3U;
    probe_configure(0x1000U);
    if (SCR(4) < 455U) {
        g_measure.scan_stage = 4U;
        return;
    }

    probe_pin_drive(10, false);
    for (uint32_t i = 0; i < 200UL; ++i) {
        if (measure_cancel_poll()) {
            g_measure.scan_stage = 6U;
            return;
        }
        probe_pin_drive(16, false);
        probe_pin_drive(14, false);
        lcr_delay_ms(5);
        probe_pin_configure(16);
        if (probe_pin_sample(16, 0) < 18U) {
            break;
        }
    }

    probe_configure(0x1000U);
    probe_pin_drive(10, true);
    probe_pin_drive(14, false);
    probe_pulse(PROBE_PIN(0), true, 10U);
    uint16_t saved_first = probe_pin_sample(16, 5);

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(8, false);
    probe_pulse(PROBE_PIN(0), false, 10U);
    uint16_t r7 = scale_sub(probe_pin_sample(14, 5));

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(2, false);
    uint16_t s14 = probe_pin_sample(14, 0);
    uint16_t s16 = probe_pin_sample(16, 5);
    uint16_t r4 = math_sat_sub16(s16, s14);
    s14 = probe_pin_sample(14, 0);
    s16 = probe_pin_sample(16, 5);
    uint16_t r5 = math_sat_sub16(s16, s14);
    /* Stock sets state 6 and aborts only when r5 > r4 + 20. */
    if (r5 > (uint16_t)(r4 + 20U)) {
        g_measure.scan_stage = 6U;
        return;
    }

    probe_configure(0x1000U);
    probe_pin_drive(16, false);
    probe_pin_drive(2, true);
    uint16_t probe_level = probe_pin_sample(14, 10);
    if (r5 > 4500U || probe_level < 4800U) {
        return;
    }

    probe_configure(0x1000U);
    probe_pin_drive(4, true);
    probe_pin_drive(14, false);
    probe_pulse(PROBE_PIN(0), true, 10U);
    r5 = probe_pin_sample(14, 0);
    uint16_t q = probe_pin_sample(16, 5);
    uint16_t r0 = math_sat_sub16(q, r5);
    uint16_t r6;
    if (r0 > r4) {
        r4 = r0;
        r7 = saved_first;
        probe_configure(0x1000U);
        probe_pin_drive(10, true);
        probe_pin_drive(14, false);
        r6 = (uint16_t)(probe_pin_sample(16, 5) - 50U);
    } else {
        probe_configure(0x1000U);
        probe_pin_drive(16, true);
        probe_pin_drive(8, false);
        probe_pulse(PROBE_PIN(0), false, 10U);
        r6 = scale_sub(probe_pin_sample(14, 5));
    }

    r5 = (uint16_t)(r7 >> 3);
    if (r5 > 200U) {
        r5 = (uint16_t)(r5 - 200U);
    }
    uint16_t limit = (r4 < 1000U) ? (uint16_t)udiv32(r4, 100UL) : (uint16_t)(r4 >> 4);
    if ((uint16_t)(r4 - 151U) >= 0x1189U) {
        return;
    }
    if (r6 >= r4) {
        return;
    }
    if ((uint16_t)(r7 + r5) >= r4) {
        return;
    }
    if (r7 <= limit) {
        return;
    }
    if (g_measure.class_id < (uint8_t)CLS_DIODE) {
        g_measure.class_id = (uint8_t)CLS_DIODE;
    }
    if (g_measure.diode_count < 6U) {
        uint8_t n = g_measure.diode_count;
        g_measure.diode_role9[n] = g_probe_roles.role_r0;
        g_measure.diode_role8[n] = g_probe_roles.role_r1;
        g_measure.diode_value[n] = r4;
        g_measure.diode_count = (uint8_t)(n + 1U);
    }
}

static uint16_t div_or_zero(uint32_t num, uint32_t den)
{
    return (den == 0UL) ? 0U : (uint16_t)udiv32(num, den);
}

static void set_roles_ratio770(uint8_t roles[3])
{
    roles[0] = g_probe_roles.role_r2; /* +24 = role+7 */
    roles[1] = g_probe_roles.role_r1; /* +25 = role+8 */
    roles[2] = g_probe_roles.role_r0; /* +26 = role+9 */
}

static void adc11_tail(bool use_770)
{
    static const uint8_t channel_for_role[3] = {1U, 3U, 6U};

    probe_configure(0x1000U);
    uint16_t sense_code = use_770 ? PROBE_PIN(14) : PROBE_PIN(16);
    probe_configure_input(sense_code);

    if (use_770) {
        probe_pin_drive(16, true);
        probe_pin_drive(2, false);
    } else {
        probe_pin_drive(4, true);
        probe_pin_drive(14, false);
    }

    uint8_t role_r2 = g_probe_roles.role_r2;
    uint8_t channel = (role_r2 < 3U) ? channel_for_role[role_r2] : 0U;
    adc_configure_channel(channel, 1U, 3U);

    uint32_t sum = 0;
    uint16_t first = 0;
    uint16_t input_mask = sense_code;
    for (uint32_t i = 0; i < 11UL; ++i) {
        if (measure_cancel_poll()) {
            g_measure.scan_stage = 6U;
            return;
        }
        probe_pulse(PROBE_PIN(0), use_770, 10U);
        probe_pin_drive(6, !use_770);
        for (uint32_t wait = 0; wait < 0x100000UL; ++wait) {
            bool high = (GPIOA_IDR & input_mask) != 0UL;
            if (use_770 ? high : !high) {
                break;
            }
        }
        probe_configure(PROBE_PIN(6));
        uint16_t raw = adc_convert_once();
        if (use_770) {
            uint16_t value = (uint16_t)(0x1000U - raw);
            if (i == 0UL) {
                first = value;
            }
            sum += value;
        } else {
            if (i == 0UL) {
                first = raw;
            }
            sum += raw;
        }
    }
    uint32_t avg = udiv32(sum - first, 10UL);
    uint16_t scaled = (uint16_t)(((avg * (uint32_t)adc_get_scale()) >> 12) & 0xffffUL);
    if (use_770) {
        g_measure.res770[5] = scaled;
        set_roles_ratio770(g_measure.roles770);
    } else {
        g_measure.res754[5] = scaled;
        set_roles_path_a(g_measure.roles754);
        g_measure.counter754++;
    }
    g_measure.scan_stage = 6U;
}

void probe_ratio_classification_stage(void)
{
    if (measure_cancel_poll()) {
        g_measure.scan_stage = 6U;
        return;
    }
    if (g_measure.scan_stage != 2U) {
        return;
    }

    /* First ratio-12 block. */
    probe_configure(0x1000U);
    probe_pin_drive(4, true);
    probe_pin_drive(14, false);
    probe_pin_drive(6, false);
    SCR(6) = probe_pin_sample(16, 10);
    SCR(30) = scale_sub(SCR(6));
    SCR(20) = probe_pin_sample(12, 0);
    uint32_t ratio12;
    if (SCR(30) > (uint16_t)(SCR(4) + 100U)) {
        ratio12 = udiv32(66011UL * math_sat_sub16(SCR(30), SCR(4)), SCR(20));
    } else {
        uint16_t saved = math_sat_sub16(SCR(30), SCR(4));
        probe_pin_configure(6);
        probe_pin_drive(0, false);
        SCR(6) = probe_pin_sample(16, 10);
        SCR(30) = scale_sub(SCR(6));
        SCR(20) = probe_pin_sample(12, 0);
        ratio12 = udiv32(100UL * math_sat_sub16(saved, SCR(20)), SCR(20));
    }
    g_measure.ratio12 = ratio12;

    if (g_measure.prev_flags == 14U || g_measure.prev_flags == 16U
        || g_measure.max770 == 0UL) {
        if (ratio12 <= g_measure.max770) {
            g_measure.flags = g_measure.prev_flags;
            g_measure.class_id = g_measure.prev_class;
            g_measure.scan_stage = 6U;
            return;
        }
        g_measure.max770 = ratio12;
    }

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    lcr_delay_ms(5);
    probe_pin_drive(2, false);
    probe_pin_drive(0, false);
    SCR(14) = probe_pin_sample(14, 5);
    if (SCR(14) <= 4000U) {
        goto ratio8_block;
    }

    /* Stock 0x08008642: with the previous probe drive state still active,
     * reconfigure selector +0, release selector +6, then take two 10/0
     * sample pairs followed by one selector +16 sample.  Do not insert an
     * extra 0x1000 reconfiguration here; it changes the settled levels. */
    probe_pin_configure(0);
    probe_pin_drive(6, false);
    SCR(14) = probe_pin_sample(14, 10);
    SCR(22) = probe_pin_sample(12, 0);
    probe_pin_configure(0);
    probe_pin_drive(6, false);
    SCR(14) = probe_pin_sample(14, 10);
    SCR(22) = probe_pin_sample(12, 0);
    SCR(8) = probe_pin_sample(16, 0);

    if (SCR(22) <= 2000U) {
        if (SCR(4) < 97U && SCR(14) > 2000U) {
            g_measure.class_id = (uint8_t)CLS_FET;
            g_measure.flags = 0x92U;
            if (SCR(8) > (uint16_t)(SCR(14) + 250U)) {
                g_measure.flags = 0x14U;
            } else {
                g_measure.res770[1] =
                    div_or_zero(7120UL * math_sat_sub16(SCR(8), SCR(14)), SCR(14));
            }
            goto adc11_770_path;
        }
        goto ratio8_block;
    }

    /* Class-10/class-4 candidate. */
    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(2, false);
    probe_pin_drive(6, true);
    uint16_t v = probe_pin_sample(14, 10);
    if (v < 1024U || g_measure.class_id >= (uint8_t)CLS_BJT) {
        g_measure.class_id = (uint8_t)CLS_BJT;
    } else {
        g_measure.class_id = (uint8_t)CLS_IDENT_2;
    }
    g_measure.flags = 14U;
    if (g_measure.class_id == (uint8_t)CLS_IDENT_2) {
        g_measure.res770[1] = math_sat_sub16(SCR(8), SCR(22));
        g_measure.scan_stage = 6U;
        return;
    }

    /* class4_770_update (0x08008710) */
    {
        g_measure.acc_update = 0;
        uint16_t base = (SCR(4) < SCR(14))
            ? (uint16_t)(SCR(14) - SCR(4)) : SCR(14);
        uint32_t cand = udiv32(66011UL * (uint32_t)base, SCR(22));
        g_measure.ratio754 = cand;
        if (g_measure.res770[0] < cand) {
            g_measure.res770[0] = cand;
            g_measure.res770[2] = udiv32(10000UL * SCR(14), 7120UL);
            g_measure.res770[1] = math_sat_sub16(SCR(8), SCR(22));
            g_measure.acc_update = 1;
        }
        if (g_measure.res770[0] < g_measure.ratio12) {
            g_measure.res770[0] = g_measure.ratio12;
            g_measure.res770[1] = math_sat_sub16(SCR(6), SCR(20));
            g_measure.res770[2] = (uint16_t)(udiv32(10000UL * SCR(30), 7120UL) + 10000UL);
            g_measure.acc_update = 1;
        } else if (g_measure.acc_update == 0U) {
            g_measure.scan_stage = 6U;
            return;
        }
        g_measure.res770[3] = udiv32(10000UL * SCR(4), 7120UL);
        g_measure.res770[5] = udiv32(10000UL * SCR(0), 7120UL);
        set_roles_ratio770(g_measure.roles770);
        g_measure.scan_stage = 6U;
        return;
    }

ratio8_block:
    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(2, false);
    probe_pin_drive(6, true);
    SCR(14) = probe_pin_sample(14, 5);
    SCR(20) = probe_pin_sample(12, 0);
    SCR(32) = scale_sub(SCR(20));
    uint32_t ratio8;
    if (SCR(14) > (uint16_t)(SCR(4) + 100U)) {
        ratio8 = udiv32(66011UL * math_sat_sub16(SCR(14), SCR(4)), SCR(32));
    } else {
        probe_pin_configure(6);
        probe_pin_drive(0, true);
        SCR(14) = probe_pin_sample(14, 5);
        SCR(20) = probe_pin_sample(12, 0);
        SCR(32) = scale_sub(SCR(20));
        uint16_t r2 = (SCR(4) < SCR(14))
            ? (uint16_t)(SCR(14) - SCR(4)) : SCR(14);
        ratio8 = udiv32(100UL * math_sat_sub16(r2, SCR(32)), SCR(32));
    }
    g_measure.ratio8 = ratio8;
    if (g_measure.prev_flags == 13U || g_measure.prev_flags == 32U
        || g_measure.max754 == 0UL) {
        if (ratio8 <= g_measure.max754) {
            g_measure.flags = g_measure.prev_flags;
            g_measure.class_id = g_measure.prev_class;
            g_measure.scan_stage = 6U;
            return;
        }
        g_measure.max754 = ratio8;
    }

    /* Class-6/class-7 block. */
    probe_configure(0x1000U);
    probe_pin_drive(4, true);
    probe_pin_drive(14, false);
    probe_pin_drive(0, true);
    SCR(6) = probe_pin_sample(16, 5);
    SCR(22) = probe_pin_sample(12, 0);
    SCR(16) = probe_pin_sample(14, 0);
    if (SCR(6) >= 4400U) {
        probe_configure(0x0200U);
        return;
    }
    probe_pin_drive(0, false);
    SCR(12) = probe_pin_sample(16, 5);
    probe_pin_configure(0);
    SCR(10) = probe_pin_sample(16, 5);
    probe_pin_drive(4, false);
    lcr_delay_ms(5);
    probe_pin_drive(4, true);
    SCR(8) = probe_pin_sample(16, 5);
    if (!(SCR(10) < 3000U && SCR(8) > 4400U
          && (uint16_t)(SCR(6) + 150U) > SCR(12))) {
        goto fallback_block;
    }

    g_measure.class_id = (uint8_t)CLS_SCR;
    g_measure.flags = 13U;
    g_measure.counter754++;
    g_measure.res754[1] = math_sat_sub16(SCR(22), SCR(16));
    g_measure.res754[5] = math_sat_sub16(SCR(6), SCR(16));
    set_roles_path_a(g_measure.roles754);

    probe_configure(0x1000U);
    probe_pin_drive(14, true);
    lcr_delay_ms(5);
    probe_pin_drive(4, false);
    if (probe_pin_sample(16, 5) > 244U) {
        goto state6;
    }
    probe_pin_drive(0, false);
    if (probe_pin_sample(12, 5) < 977U) {
        goto state6;
    }
    if (probe_pin_sample(16, 0) < 733U) {
        goto state6;
    }
    probe_pin_configure(0);
    if (probe_pin_sample(16, 5) < 733U) {
        goto state6;
    }
    probe_pin_drive(4, true);
    lcr_delay_ms(5);
    probe_pin_drive(4, false);
    if (probe_pin_sample(16, 5) > 244U) {
        goto state6;
    }
    g_measure.class_id = (uint8_t)CLS_TRIAC;

state6:
    g_measure.scan_stage = 6U;
    return;

fallback_block:
    probe_configure(0x1000U);
    probe_pin_drive(14, false);
    probe_pin_drive(0, true);
    lcr_delay_ms(5);
    probe_pin_configure(0);
    probe_pin_drive(4, true);
    probe_pin_drive(6, true);
    SCR(8) = probe_pin_sample(16, 5);
    SCR(30) = scale_sub(SCR(8));
    SCR(22) = probe_pin_sample(12, 0);
    SCR(32) = scale_sub(SCR(22));
    SCR(16) = probe_pin_sample(14, 0);
    if (SCR(32) > 2557U) {
        g_measure.class_id = (uint8_t)CLS_BJT;
        g_measure.flags = 13U;
        g_measure.acc_update = 0;
        uint32_t cand = udiv32(66011UL * math_sat_sub16(SCR(30), SCR(4)), SCR(32));
        g_measure.ratio754 = cand;
        if (g_measure.res754[0] < cand) {
            g_measure.res754[0] = cand;
            g_measure.res754[1] = math_sat_sub16(SCR(22), SCR(16));
            g_measure.res754[2] = udiv32(10000UL * SCR(30), 7120UL);
            g_measure.acc_update = 1;
        }
        if (g_measure.res754[0] < g_measure.ratio8) {
            g_measure.res754[0] = g_measure.ratio8;
            g_measure.res754[1] = math_sat_sub16(SCR(20), SCR(14));
            g_measure.res754[2] =
                (uint16_t)(udiv32(10000UL * SCR(14), 7120UL) + 10000UL);
            g_measure.acc_update = 1;
        } else if (g_measure.acc_update == 0U) {
            g_measure.scan_stage = 6U;
            return;
        }
        g_measure.res754[3] = udiv32(10000UL * SCR(4), 7120UL);
        g_measure.res754[4] = udiv32(10000UL * SCR(0), 7120UL);
        set_roles_path_a(g_measure.roles754);
        g_measure.scan_stage = 6U;
        return;
    }

    if (SCR(4) >= 97U || SCR(30) <= 3400U) {
        g_measure.scan_stage = 3U;
        return;
    }
    g_measure.class_id = (uint8_t)CLS_FET;
    g_measure.flags = 0xA2U;
    if (SCR(8) > (uint16_t)(SCR(16) + 250U)) {
        g_measure.flags = 0x24U;
    } else {
        g_measure.res754[1] = div_or_zero(7120UL * math_sat_sub16(SCR(8), SCR(16)), SCR(30));
    }
    goto adc11_754_path;

adc11_770_path:
    adc11_tail(true);
    return;
adc11_754_path:
    adc11_tail(false);
    return;
}

/* Shared resistance formula for the automatic and manual acquisition paths:
 * high-resistance branch uses 47000 and the >=80000 correction, low-resistance
 * branch uses 7120 saturating subtraction.  Returns false when the B channel
 * is too low for a valid long-range divider reading. */
static bool resistance_from_samples(uint16_t A, uint16_t B, uint16_t second,
                                    uint16_t min_a, uint16_t max_pq, uint16_t q,
                                    uint32_t *value, uint8_t *flag)
{
    if (q >= 169U) {
        uint16_t r7 = (second > min_a) ? second : min_a;
        uint16_t r4 = (max_pq < q) ? max_pq : q;
        uint16_t x = scale_sub(r7);
        uint32_t q1 = (x != 0U)
            ? udiv32(7120UL * math_sat_sub16(r7, min_a), x) : 0UL;
        uint32_t q2 = (r4 != 0U)
            ? udiv32(7120UL * math_sat_sub16(max_pq, r4), r4) : 0UL;
        *value = (q1 + q2) >> 1;
        *flag = 0U;
        return true;
    }
    if (B < 38U) {
        return false;
    }
    uint16_t scale = adc_get_scale();
    uint32_t q1 = (scale > A)
        ? udiv32(47000UL * A, scale - A) : 0UL;
    uint32_t q2 = (B != 0U)
        ? udiv32(47000UL * (uint32_t)(scale - B), B) : 0UL;
    /* Average without overflowing q1+q2 (each can approach 2^32/2 at the
     * rail) and replace (avg*100)/1000 with the mathematically identical
     * floor(avg/10) to avoid a 32-bit overflow. */
    uint32_t avg = (q1 >> 1) + (q2 >> 1) + ((q1 & q2 & 1UL) != 0UL ? 1UL : 0UL);
    uint32_t val = udiv32(avg, 10UL);
    if (val >= 80000UL) {
        uint64_t x = val;
        uint64_t total = lmul64(lmul64(x, 3311ULL), 100ULL)
                       + lmul64(lmul64(x, x), 4ULL)
                       + 45526000000ULL;
        val = udiv64_32(total, 1000000UL);
    }
    *value = val;
    *flag = 1U;
    return true;
}

void rl_candidate_acquisition(void)
{
    if (measure_cancel_poll()) {
        g_measure.scan_stage = 6U;
        return;
    }
    if (g_measure.class_id >= (uint8_t)CLS_DIODE
        && g_measure.class_id <= (uint8_t)CLS_TRIAC) {
        return;
    }
    if (g_measure.scan_stage == 5U || g_measure.scan_stage == 6U) {
        g_measure.sample_count = 10U;
        discharge_probes(true);
        return;
    }

    g_measure.scan_stage = 4U;
    uint8_t pinmask = (uint8_t)((1UL << g_probe_roles.role_r0)
                              | (1UL << g_probe_roles.role_r1));
    g_measure.rl_pin_cur = pinmask;
    if (pinmask != g_measure.rl_pin_prev) {
        g_measure.rl_pin_prev = pinmask;
        g_measure.scan_stage = 6U;
        return;
    }
    g_measure.rl_pin_prev = pinmask;

    g_measure.sample_count = 50U;
    discharge_probes(true);
    if (measure_cancelled()) {
        return;
    }

    probe_pin_drive(4, true);
    probe_pin_drive(14, false);

    /* First stabilization loop. */
    uint8_t count1 = 0U;
    uint16_t prev = 0U;
    uint16_t first = 0U;
    uint16_t second = 0U;
    for (;;) {
        if (measure_cancel_poll()) {
            g_measure.scan_stage = 6U;
            return;
        }
        first = probe_pin_sample(14, 5);
        second = probe_pin_sample(16, 0);
        int16_t diff = (int16_t)(second - prev);
        if (diff < 0 || diff < 3) {
            break;
        }
        ++count1;
        prev = second;
        if (count1 >= 30U) {
            break;
        }
    }
    if (count1 == 30U) {
        g_measure.scan_stage = 5U;
        return;
    }
    uint16_t min_a = (first < second) ? first : second;

    probe_configure(0x0800U);
    probe_pin_drive(10, false);
    probe_pin_drive(14, false);
    if (probe_pin_sample(16, 10) > 55U) {
        g_measure.scan_stage = 6U;
        return;
    }

    probe_configure(0x1000U);
    probe_pin_drive(10, true);
    probe_pin_drive(14, false);
    uint16_t A = probe_pin_sample(16, 25);

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(2, false);

    /* Second stabilization loop. */
    uint8_t count2 = 0U;
    uint16_t prev2 = 0U;
    uint16_t p = 0U;
    uint16_t q = 0U;
    for (;;) {
        if (measure_cancel_poll()) {
            g_measure.scan_stage = 6U;
            return;
        }
        p = probe_pin_sample(16, 5);
        q = probe_pin_sample(14, 0);
        int16_t diff = (int16_t)(q - prev2);
        if (diff < 0 || diff < 3) {
            break;
        }
        ++count2;
        prev2 = q;
        if (count2 >= 30U) {
            break;
        }
    }
    if (count2 == 30U) {
        g_measure.scan_stage = 6U;
        return;
    }
    uint16_t max_pq = (p > q) ? p : q;

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(8, false);
    uint16_t B = probe_pin_sample(14, 25);

    if (!(second >= 4000U || A <= 97U)) {
        g_measure.scan_stage = 6U;
        return;
    }
    if (A >= 4850U) {
        g_measure.sample_count = 10U;
        discharge_probes(true);
        return;
    }

    uint32_t n = g_measure.rl_count;
    if (n >= 3UL) {
        g_measure.scan_stage = 6U;
        return;
    }

    uint32_t val;
    uint8_t flag;
    if (!resistance_from_samples(A, B, second, min_a, max_pq, q, &val, &flag)) {
        g_measure.scan_stage = 6U;
        return;
    }

    g_measure.rl_value[n] = val;
    g_measure.rl_role_r0[n] = g_probe_roles.role_r0;
    g_measure.rl_role_r1[n] = g_probe_roles.role_r1;
    g_measure.rl_flag[n] = flag;
    g_measure.rl_count = (uint16_t)(n + 1UL);
    g_measure.rl_pin_cur |= pinmask;
    g_measure.scan_stage = 6U;
    g_measure.class_id = (uint8_t)CLS_RL;
}

/* Fast manual/live resistance measurement for a single known role pair.
 * Mirrors the stock rl_candidate_acquisition math but uses direct scaled ADC
 * averages with short settling and bounded loops, polling TEST cancellation;
 * no full six-pair scan/capacitance timing is involved. */
bool measure_manual_resistance(uint8_t r0, uint8_t r1, uint8_t r2,
                               uint32_t *value, uint8_t *flag)
{
    if (value == 0 || flag == 0 || r0 > 2U || r1 > 2U || r2 > 2U
        || r0 == r1 || r0 == r2 || r1 == r2) {
        return false;
    }
    configure_probe_roles(r0, r1, r2);
    g_measure.sample_count = 50U;
    /* Brief discharge of all drive paths, then release to analog. */
    probe_drive(0x0800U, false);
    lcr_delay_ms(2U);
    probe_configure(0x1000U);
    if (measure_cancel_poll()) {
        return false;
    }

    /* Phase 1 preconditioning: driveA_r0 high, sense_r1 low.  Use the
     * stock settling/sampling selectors so manual readings match the
     * automatic resistance path instead of sampling an unsettled divider. */
    probe_pin_drive(4, true);
    probe_pin_drive(14, false);
    uint16_t prev = 0U;
    uint16_t first = 0U;
    uint16_t second = 0U;
    uint8_t count1 = 0U;
    for (;;) {
        if (measure_cancel_poll()) {
            probe_configure(0x1000U);
            return false;
        }
        first = sample_probe_adc(PROBE_PIN(14), 5U);
        second = sample_probe_adc(PROBE_PIN(16), 0U);
        int16_t diff = (int16_t)(second - prev);
        if (diff < 0 || diff < 3) {
            break;
        }
        ++count1;
        prev = second;
        if (count1 >= 30U) {
            break;
        }
    }
    if (count1 == 30U) {
        probe_configure(0x1000U);
        return false;
    }
    uint16_t min_a = (first < second) ? first : second;

    probe_configure(0x0800U);
    probe_pin_drive(10, false);
    probe_pin_drive(14, false);
    if (sample_probe_adc(PROBE_PIN(16), 10U) > 55U) {
        probe_configure(0x1000U);
        return false;
    }

    probe_configure(0x1000U);
    probe_pin_drive(10, true);
    probe_pin_drive(14, false);
    uint16_t A = sample_probe_adc(PROBE_PIN(16), 25U);
    if (measure_cancel_poll()) {
        probe_configure(0x1000U);
        return false;
    }

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(2, false);
    uint16_t prev2 = 0U;
    uint16_t p = 0U;
    uint16_t q = 0U;
    uint8_t count2 = 0U;
    for (;;) {
        if (measure_cancel_poll()) {
            probe_configure(0x1000U);
            return false;
        }
        p = sample_probe_adc(PROBE_PIN(16), 5U);
        q = sample_probe_adc(PROBE_PIN(14), 0U);
        int16_t diff = (int16_t)(q - prev2);
        if (diff < 0 || diff < 3) {
            break;
        }
        ++count2;
        prev2 = q;
        if (count2 >= 30U) {
            break;
        }
    }
    if (count2 == 30U) {
        probe_configure(0x1000U);
        return false;
    }
    uint16_t max_pq = (p > q) ? p : q;

    probe_configure(0x1000U);
    probe_pin_drive(16, true);
    probe_pin_drive(8, false);
    uint16_t B = sample_probe_adc(PROBE_PIN(14), 25U);
    if (measure_cancel_poll()) {
        probe_configure(0x1000U);
        return false;
    }

    if (!(second >= 4000U || A <= 97U) || A >= 4850U) {
        probe_configure(0x1000U);
        return false;
    }
    uint32_t val;
    uint8_t result_flag;
    if (!resistance_from_samples(A, B, second, min_a, max_pq, q, &val, &result_flag)) {
        probe_configure(0x1000U);
        return false;
    }
    probe_configure(0x1000U);
    *value = val;
    *flag = result_flag;
    return true;
}
