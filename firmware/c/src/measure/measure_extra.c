/* Measurement helper implementations for diode/C/ESR/Vloss/inductance and
 * UART pin diagnostics. All measurement work is performed by the clean C
 * probe/ADC/timing drivers; no stock machine code is called.
 */
#include "measure_extra.h"
#include "adc.h"
#include "board.h"
#include "inductance_tables.h"
#include "config.h"
#include "math.h"
#include "measure.h"
#include "probe.h"
#include "regs.h"
#include "timing.h"

static uint32_t mul_div_u32(uint32_t value, uint32_t mul, uint32_t div)
{
    /* 64-bit intermediate: the 0.7909*delta and 0.5347*raw correction terms
     * must not wrap when delta is near the top of the accumulated ADC range. */
    if (div == 0UL) {
        return 0UL;
    }
    return (uint32_t)udiv64_32((uint64_t)value * (uint64_t)mul, div);
}

/* Stock 0x08002454 pin-contact check and scan-stage selector.
 * In addition to the optional serial diagnostic it samples three role phases,
 * fills scratch fields SCR(0/4/6/8/10/16/26/28), and writes the scan stage
 * (0x20000030) with 1, 2 or 3.  That stage gates path A (requires 1), the
 * ratio/transistor stage (requires 2), and is the crucial starting state for
 * transistor/MOSFET/IGBT detection. */
void pin_check_diagnostics(void)
{
#if OPENLCR_FEATURE_SERIAL_DIAG
    lcr_uart_puts("===============Check Pin===============\r\n");
    uint8_t r0 = (uint8_t)(g_probe_roles.role_r0 + 1U);
    uint8_t r1 = (uint8_t)(g_probe_roles.role_r1 + 1U);
    uint8_t r2 = (uint8_t)(g_probe_roles.role_r2 + 1U);
    char line[8];
    line[0] = (char)('0' + r0);
    line[1] = ',';
    line[2] = ' ';
    line[3] = (char)('0' + r1);
    line[4] = ',';
    line[5] = ' ';
    line[6] = (char)('0' + r2);
    line[7] = '\0';
    lcr_uart_puts(line);
    lcr_uart_puts("\r\n");
#endif

    probe_configure(0x1000U);
    probe_pin_drive(16U, true);
    probe_pin_drive(2U, false);
    probe_pin_drive(0U, true);
    SCR(0) = probe_pin_sample(14U, 5U);

    probe_drive(0x0200U, false);
    lcr_delay_ms(1U);
    probe_configure(0x1000U);
    probe_pin_drive(16U, true);
    probe_pin_drive(2U, false);
    SCR(4) = probe_pin_sample(14U, 5U);

    probe_drive(0x0200U, false);
    lcr_delay_ms(10U);
    probe_configure(0x1000U);
    probe_pin_drive(16U, true);
    probe_pin_drive(2U, false);
    probe_pin_drive(0U, false);
    SCR(16) = probe_pin_sample(14U, 5U);
    SCR(26) = math_abs_diff16(SCR(16), SCR(0));

    probe_configure(0x1000U);
    probe_pin_drive(4U, true);
    probe_pin_drive(14U, false);
    probe_pin_drive(0U, true);
    SCR(6) = math_sat_sub16(adc_get_scale(), probe_pin_sample(16U, 5U));

    probe_drive(0x0800U, false);
    lcr_delay_ms(10U);
    probe_configure(0x1000U);
    probe_pin_drive(4U, true);
    probe_pin_drive(14U, false);
    probe_pin_drive(0U, false);
    SCR(8) = math_sat_sub16(adc_get_scale(), probe_pin_sample(16U, 5U));

    probe_configure(0x1000U);
    probe_pin_drive(4U, true);
    probe_pin_drive(14U, false);
    probe_pin_configure(0U);
    SCR(10) = math_sat_sub16(adc_get_scale(), probe_pin_sample(16U, 5U));

    SCR(28) = math_abs_diff16(SCR(6), SCR(8));

    uint16_t d1 = SCR(26);
    uint16_t d2 = SCR(28);
    uint8_t state;
    if (d1 < 289U && d2 < 289U) {
        state = 3U;
    } else {
        uint16_t sum_a = (uint16_t)(SCR(8) + d1);
        uint16_t sum_b = (uint16_t)(SCR(0) + d2);
        if (sum_a < sum_b) {
            SCR(0) = SCR(8);
            SCR(4) = SCR(10);
        }
        uint16_t level = SCR(0);
        if (level <= 115U) {
            state = 2U;
        } else {
            uint16_t limit = (uint16_t)(level * 2U + 20U);
            uint16_t other = SCR(4);
            if (limit <= other) {
                state = 2U;
            } else if (other <= 215U) {
                state = 2U;
            } else {
                state = 1U;
            }
        }
    }
    g_measure.scan_stage = state;
}

/* Stock 0x08003A8C diode current helper. */
uint32_t class3_ir_value_helper(uint8_t role_a, uint8_t role_b)
{
    if (role_a > 2U || role_b > 2U) {
        return 0U;
    }
    probe_drive(kProbeSense[role_a], true);
    probe_drive(kProbeDriveA[role_b], false);

    uint16_t sample = adc_get_scale();
    for (uint32_t n = 0; n < 1000UL; ++n) {
        uint16_t prev = sample;
        sample = sample_probe_adc(kProbeSense[role_b], 0U);
        probe_configure(kProbeDriveA[role_b]);
        probe_drive(kProbeDriveB[role_b], false);
        if (sample < prev) {
            continue;
        }
        break;
    }
    probe_configure(0x1000U);
    if (sample == 0U) {
        return 0U;
    }
    /* sample*100000 overflows 32 bits for large ADC samples. */
    return (uint32_t)udiv64_32((uint64_t)sample * 100000ULL, 47000UL);
}

/* Stock 0x08007230: repeated charge/discharge pulse ADC helper. */
uint16_t class3_cap_value_helper(uint8_t role_a, uint8_t role_b)
{
    if (role_a > 2U || role_b > 2U) {
        return 0U;
    }
    probe_configure(0x1000U);
    uint32_t sum = 0U;
    uint32_t count = 0U;
    for (uint32_t round = 0UL; round < 100UL; ++round) {
        probe_drive(kProbeSense[role_a], true);
        probe_drive(kProbeSense[role_b], false);
        probe_drive(kProbeDriveA[role_a], true);
        probe_drive(kProbeDriveB[role_a], false);
        lcr_delay_us(50);
        uint16_t high = sample_probe_adc(kProbeSense[role_b], 0U);

        probe_drive(kProbeSense[role_a], false);
        probe_drive(kProbeDriveB[role_b], true);
        lcr_delay_us(50);
        uint16_t low = sample_probe_adc(kProbeSense[role_b], 0U);

        if (high > low) {
            sum += (uint16_t)(high - low);
            ++count;
        }
    }
    probe_configure(0x1000U);
    if (count == 0UL || sum == 0UL) {
        return 0U;
    }
    uint32_t avg = udiv32(sum, count);
    int32_t corrected = (int32_t)avg - (int32_t)mul_div_u32(avg, 7909UL, 10000UL) + 708;
    if (corrected < 0) {
        corrected = 0;
    }
    return (uint16_t)((uint32_t)corrected & 0xffffUL);
}

/* Stock 0x08002F5C capacitor ESR acquisition, ported at the direct-GPIO /
 * raw-ADC level.  It uses the role sense pins (PA1/PA3/PA6) and drive-A pins
 * (PA4/PA7/PB2) only; drive-B pins are not touched here.  Every conversion is
 * configured for sample time selector 3 and rank 1 on the selected channel,
 * and the 12-bit ADC result is read raw (no scale/averaging) exactly where the
 * stock loop stores a halfword.  The four accumulated samples per round are:
 *   s0: channel(role_b), SA analog, SB driven low, DB high
 *   s1: channel(role_a), SA analog, SB low, DB released, DA pulsed high
 *   s2: channel(role_a), SA driven low, SB analog, DA high
 *   s3: channel(role_b), SA low, SB analog, DB pulsed high
 * The initial accumulators are +1 in the s0/s1 groups (stock stack slots
 * 36 and 28), which cancels in delta but stays in the ESR denominator. */
static const uint8_t kSensePin[3] = {1U, 3U, 6U};
static const uint8_t kSenseChan[3] = {1U, 3U, 6U};
static const uint8_t kDriveAPin[3] = {4U, 7U, 2U};
static const uint8_t kDriveAPortB[3] = {0U, 0U, 1U};

static volatile uint32_t *gpio_moder_ptr(uint8_t port_b)
{
    return port_b ? &GPIOB_MODER : &GPIOA_MODER;
}

static volatile uint32_t *gpio_odr_ptr(uint8_t port_b)
{
    return port_b ? &GPIOB_ODR : &GPIOA_ODR;
}

/* Stock writes the mode field in two read-modify-write steps: clear the
 * two-bit field, then OR the requested mode. */
static void gpio_mode_set(volatile uint32_t *moder, uint8_t pin, uint32_t mode)
{
    uint32_t shift = (uint32_t)pin * 2UL;
    uint32_t mask = 3UL << shift;
    uint32_t v = *moder & ~mask;
    *moder = v;
    *moder = *moder | ((mode & 3UL) << shift);
}

static void gpio_mode_or_analog(volatile uint32_t *moder, uint8_t pin)
{
    uint32_t shift = (uint32_t)pin * 2UL;
    *moder = *moder | (3UL << shift);
}

static void gpio_odr_clear(volatile uint32_t *odr, uint8_t pin)
{
    *odr = *odr & ~(1UL << pin);
}

static void gpio_odr_set(volatile uint32_t *odr, uint8_t pin)
{
    *odr = *odr | (1UL << pin);
}

static void adc_config_and_convert_raw(uint8_t channel)
{
    adc_configure_channel(channel, 1U, 3U);
    adc_start_wait_clear();
}

static uint16_t adc_two_convert_u16(uint8_t channel)
{
    adc_config_and_convert_raw(channel);
    adc_config_and_convert_raw(channel);
    return (uint16_t)(adc_read_data_word() & 0xffffUL);
}

/* Stock's soft-float delta -> trim transform:
 *   trim = trunc(delta - (trunc(delta * 0.7909) - 708.0))
 *       = 708 + floor(0.2091 * delta)  (except for a handful of exact
 *         double-rounding boundary products listed below). */
static uint32_t esr_trim_from_delta(uint32_t delta)
{
    uint32_t trim = 708UL + (uint32_t)udiv64_32(
        lmul64((uint64_t)delta, 2091ULL), 10000UL);
    static const uint32_t anomalies[] = {
        10000UL, 20000UL, 40000UL, 80000UL, 160000UL, 310000UL, 320000UL,
        330000UL, 620000UL, 630000UL, 640000UL, 650000UL, 660000UL
    };
    for (uint32_t i = 0U; i < sizeof(anomalies) / sizeof(anomalies[0]); ++i) {
        if (delta == anomalies[i]) {
            return trim - 1UL;
        }
    }
    return trim;
}

void acquire_esr(uint8_t role_a, uint8_t role_b)
{
    if (role_a > 2U || role_b > 2U) {
        g_measure.esr_centiohm = 0U;
        return;
    }

    uint8_t ch_a = kSenseChan[role_a];
    uint8_t ch_b = kSenseChan[role_b];
    uint8_t pin_sa = kSensePin[role_a];
    uint8_t pin_sb = kSensePin[role_b];
    uint8_t pin_da = kDriveAPin[role_a];
    uint8_t pin_db = kDriveAPin[role_b];
    uint8_t da_port_b = kDriveAPortB[role_a];
    uint8_t db_port_b = kDriveAPortB[role_b];

    volatile uint32_t *moder_sa = gpio_moder_ptr(0U);
    volatile uint32_t *moder_sb = gpio_moder_ptr(0U);
    volatile uint32_t *odr_sa = gpio_odr_ptr(0U);
    volatile uint32_t *odr_sb = gpio_odr_ptr(0U);
    volatile uint32_t *moder_da = gpio_moder_ptr(da_port_b);
    volatile uint32_t *odr_da = gpio_odr_ptr(da_port_b);
    volatile uint32_t *moder_db = gpio_moder_ptr(db_port_b);
    volatile uint32_t *odr_db = gpio_odr_ptr(db_port_b);

    discharge_probes();

    /* Setup: drive the role-a sense pin low, hold the role-b sense pin low
     * for 10 ms as a discharge, then release both to analog, pulse drive-A
     * of role_b high for 12 us, and discard one ADC conversion on ch_b. */
    gpio_mode_set(moder_sa, pin_sa, 1U);
    gpio_odr_clear(odr_sa, pin_sa);
    gpio_mode_set(moder_sb, pin_sb, 1U);
    gpio_odr_clear(odr_sb, pin_sb);
    lcr_delay_ms(10U);

    gpio_mode_or_analog(moder_sa, pin_sa);
    gpio_mode_or_analog(moder_sb, pin_sb);
    gpio_mode_set(moder_sa, pin_sa, 1U);
    gpio_odr_clear(odr_sa, pin_sa);

    gpio_mode_set(moder_db, pin_db, 1U);
    gpio_odr_clear(odr_db, pin_db);
    gpio_odr_set(odr_db, pin_db);
    lcr_delay_us(12U);
    gpio_mode_or_analog(moder_db, pin_db);

    adc_config_and_convert_raw(ch_b); /* pre-loop discard on role_b channel */

    uint32_t s0 = 1UL, s1 = 1UL, s2 = 0UL, s3 = 0UL;
    for (uint32_t round = 0UL; round < 100UL; ++round) {
        uint16_t sample0;
        uint16_t sample1;
        uint16_t sample2;
        uint16_t sample3;

        /* Round start: SA analog, SB driven low, DB driven high. */
        gpio_mode_or_analog(moder_sa, pin_sa);
        gpio_mode_set(moder_sb, pin_sb, 1U);
        gpio_odr_clear(odr_sb, pin_sb);
        gpio_mode_set(moder_db, pin_db, 1U);
        gpio_odr_clear(odr_db, pin_db);
        gpio_odr_set(odr_db, pin_db);

        /* Sample 0: two ch_b conversions, read after the second. */
        sample0 = adc_two_convert_u16(ch_b);

        /* Conversion A1 on ch_a completes before the drive pins move. */
        adc_config_and_convert_raw(ch_a);

        /* Release DB high, configure DA as output (ODR retains its previous
         * value, exactly like stock), start conversion A2, wait 1 us, drive
         * DA high, wait 6 us, release DA to analog, then read sample 1. */
        gpio_mode_or_analog(moder_db, pin_db);
        gpio_mode_set(moder_da, pin_da, 1U);
        adc_start_conversion();
        lcr_delay_us(1U);
        gpio_odr_set(odr_da, pin_da);
        lcr_delay_us(6U);
        gpio_mode_or_analog(moder_da, pin_da);
        adc_wait_endc_clear();
        sample1 = (uint16_t)(adc_read_data_word() & 0xffffUL);

        /* Both sense pins low for 200 us, then SB analog and SA low; drive
         * DA high, take two ch_a conversions and read sample 2. */
        gpio_mode_set(moder_sa, pin_sa, 1U);
        gpio_odr_clear(odr_sa, pin_sa);
        gpio_mode_set(moder_sb, pin_sb, 1U);
        gpio_odr_clear(odr_sb, pin_sb);
        lcr_delay_us(200U);

        gpio_mode_or_analog(moder_sa, pin_sa);
        gpio_mode_or_analog(moder_sb, pin_sb);
        gpio_mode_or_analog(moder_sb, pin_sb);
        gpio_mode_set(moder_sa, pin_sa, 1U);
        gpio_odr_clear(odr_sa, pin_sa);

        gpio_mode_set(moder_da, pin_da, 1U);
        gpio_odr_clear(odr_da, pin_da);
        gpio_odr_set(odr_da, pin_da);

        adc_config_and_convert_raw(ch_a);
        adc_config_and_convert_raw(ch_a);
        sample2 = (uint16_t)(adc_read_data_word() & 0xffffUL);

        /* Start D1 on ch_b, release DA, configure DB output (ODR retains its
         * high level), start D2, wait 1 us, set DB high, wait 6 us, release
         * DB to analog, wait for ENDC and read sample 3. */
        adc_config_and_convert_raw(ch_b);
        gpio_mode_or_analog(moder_da, pin_da);
        gpio_mode_set(moder_db, pin_db, 1U);
        adc_start_conversion();
        lcr_delay_us(1U);
        gpio_odr_set(odr_db, pin_db);
        lcr_delay_us(6U);
        gpio_mode_or_analog(moder_db, pin_db);
        adc_wait_endc_clear();
        sample3 = (uint16_t)(adc_read_data_word() & 0xffffUL);

        /* Both sense pins low for 200 us, then both analog for the next
         * round. */
        gpio_mode_set(moder_sa, pin_sa, 1U);
        gpio_odr_clear(odr_sa, pin_sa);
        gpio_mode_set(moder_sb, pin_sb, 1U);
        gpio_odr_clear(odr_sb, pin_sb);
        lcr_delay_us(200U);
        gpio_mode_or_analog(moder_sa, pin_sa);
        gpio_mode_or_analog(moder_sb, pin_sb);

        s0 += (uint32_t)sample0;
        s1 += (uint32_t)sample1;
        s2 += (uint32_t)sample2;
        s3 += (uint32_t)sample3;
    }

    uint32_t a = s0 + s2;
    uint32_t b = s1 + s3;
    uint32_t delta = (b > a) ? (b - a) : 0UL;
    uint32_t trim = esr_trim_from_delta(delta);
    uint32_t denom = a + trim;
    if (denom == 0UL) {
        g_measure.esr_centiohm = 0U;
        return;
    }
    uint32_t raw = (uint32_t)udiv64_32(
        (uint64_t)trim * 3200ULL, (uint64_t)denom);
    /* Stock stores the raw u16 and applies the two correction regions using
     * f64 then truncates the magnitude.  Rational equivalents:
     *   raw >= 193 : raw - (0.5347*raw - 128) = 0.4653*raw + 128
     *   raw <  193 : |raw - (360 - 2.26*raw)| = |3.26*raw - 360|
     * raw==150 lands on 128.99999999999994 in stock's f64 path -> 128. */
    uint32_t corrected;
    if (raw >= 193UL) {
        corrected = 128UL + (uint32_t)udiv64_32(
            lmul64((uint64_t)raw, 4653ULL), 10000UL);
    } else {
        int32_t num = (int32_t)(326UL * raw) - 36000;
        if (num < 0) {
            num = -num;
        }
        corrected = udiv32((uint32_t)num, 100UL);
        if (raw == 150UL) {
            corrected = 128UL;
        }
    }
    uint16_t result = (uint16_t)(corrected & 0xffffUL);
    g_measure.esr_centiohm = (result < 500U) ? result : 0U;
}

/* Stock 0x08004408 capacitor voltage-loss tail, ported at the direct-GPIO /
 * raw-ADC level.  role_a selects the drive-A pin and ADC channel; role_b
 * selects the sense pin driven low during the pulse.  It returns immediately
 * when a loss byte is already present.  The timing precheck normalizes
 * cg_value according to the signed exponent byte:
 *   n = cg_value; while ((u8)(exponent + 15) < 7) n = (n + 5) / 10;
 * and aborts before driving when n > 5000 or (u16)n < 50. */
static uint32_t adc_two_convert_word(uint8_t channel)
{
    adc_config_and_convert_raw(channel);
    adc_config_and_convert_raw(channel);
    return adc_read_data_word();
}

void acquire_voltage_loss(uint8_t role_a, uint8_t role_b)
{
    if (role_a > 2U || role_b > 2U) {
        return;
    }
    if (g_measure.loss_percent != 0U) {
        return;
    }

    uint8_t channel_a = kSenseChan[role_a];
    uint8_t pin_a = kDriveAPin[role_a];
    uint8_t port_a_b = kDriveAPortB[role_a];

    discharge_probes();

    /* Role-b sense pin: MODER output, OTYPER cleared, ODR cleared (low). */
    probe_drive(kProbeSense[role_b], false);
    /* Role-a drive-A pin: MODER output, OTYPER cleared, ODR cleared (low). */
    probe_drive(kProbeDriveA[role_a], false);

    uint32_t baseline = adc_two_convert_word(channel_a);
    uint32_t cg = g_measure.cg_value;
    uint8_t r7 = (uint8_t)((uint8_t)g_measure.timing_exponent + 15U);
    while (r7 < 7U) {
        cg = udiv32(cg + 5UL, 10UL);
        r7 = (uint8_t)(r7 + 1U);
    }
    if (cg > 5000UL) {
        return;
    }
    uint16_t delay_count = (uint16_t)(cg & 0xffffUL);
    if (delay_count < 50U) {
        return;
    }

    volatile uint32_t *odr_a = gpio_odr_ptr(port_a_b);
    gpio_odr_set(odr_a, pin_a);

    /* Stock loop increments its halfword counter by 2 until >= delay_count. */
    for (uint16_t i = 0U; i < delay_count; i = (uint16_t)(i + 2U)) {
        lcr_delay_us(5U);
    }

    /* configure_probe_gpio(0x800): release all drive pins to analog. */
    probe_configure(0x0800U);

    uint32_t early = adc_two_convert_word(channel_a);
    for (uint16_t i = 0U; i < delay_count; ++i) {
        lcr_delay_us(5U);
    }
    uint32_t late = adc_two_convert_word(channel_a);

    uint32_t e = (early > baseline) ? (early - baseline) : 0UL;
    uint32_t l = (late > baseline) ? (late - baseline) : 0UL;
    if (e > l) {
        uint32_t diff = e - l;
        if (diff != 0UL) {
            uint32_t ratio = udiv32(250UL * diff, e);
            g_measure.loss_percent = (uint8_t)(ratio & 0xffUL);
        }
    }
    discharge_probes();
}

/* Stock 0x08004790 Zener sampling, range flag and class selection.  The
 * function waits 2 s (systick_delay_ticks(2000)) after every sample like
 * stock.  bit1 of zener_flags is set first, then cleared for the low
 * 101..999 band (scaled x10).  Unlike stock, class 15 is kept for every
 * reading so the measured voltage is always rendered; the range flag drives
 * the reverse-insertion warning. */
void zener_sample_and_scale(void)
{
    if ((g_measure.zener_flags & 1U) == 0U) {
        return;
    }
    g_measure.class_id = (uint8_t)CLS_ZENER;
    uint16_t scaled = adc_average_scaled(2U, 12U, g_measure.sample_count);
    /* Saturate instead of wrapping the 16-bit value: an over-range input
     * must stay > 33.00 V and be reported invalid, never roll into range. */
    uint32_t product = (uint32_t)scaled * 10UL;
    uint16_t value = (product > 0xffffUL) ? 0xffffU : (uint16_t)product;
    g_measure.zener_flags |= 2U;
    g_measure.zener_value = value;
    if ((uint32_t)value - 101UL < 899UL) {
        g_measure.zener_flags &= (uint8_t)~2U;
    }
    lcr_delay_ms(2000U);
}

/* Stock 0x08004D5C piecewise-linear response-curve lookup.  Breakpoints are
 * integer count values; response values are Q8 fixed point. */
static int32_t ind_curve_interp(const uint16_t *bp, const int32_t *val_q8,
                                uint32_t count, uint32_t x)
{
    if (count == 0U) {
        return 0;
    }
    if (x <= (uint32_t)bp[0]) {
        return val_q8[0];
    }
    if (x >= (uint32_t)bp[count - 1U]) {
        return val_q8[count - 1U];
    }
    for (uint32_t i = 0U; i + 1U < count; ++i) {
        if (x >= (uint32_t)bp[i] && x <= (uint32_t)bp[i + 1U]) {
            uint32_t span = (uint32_t)bp[i + 1U] - (uint32_t)bp[i];
            if (span == 0U) {
                return val_q8[i];
            }
            int32_t dy = val_q8[i + 1U] - val_q8[i];
            uint32_t ady = (dy >= 0) ? (uint32_t)dy : (uint32_t)(-dy);
            uint32_t frac = (uint32_t)udiv64_32(
                lmul64(x - (uint32_t)bp[i], ady), span);
            return val_q8[i] + ((dy >= 0) ? (int32_t)frac : -(int32_t)frac);
        }
    }
    return val_q8[count - 1U];
}

/* -ln(1 - 1235/x) in Q12 fixed point for x > 1235.
 *
 * Stock computes 1235.0 / x as double, subtracts it from 1.0, then calls its
 * soft-float natural log.  This is the equivalent integer logarithm:
 * normalise the ratio to m in [1,2), use ln(m) = 2*(z+z^3/3+z^5/5+...)
 * with z=(m-1)/(m+1) (|z| <= 1/3) and subtract (k+1)*ln(2). */
static uint32_t ind_log_neg_q12(uint32_t x)
{
    if (x <= 1235UL) {
        return 0U;
    }
    uint32_t ratio = (uint32_t)udiv64_32(
        (uint64_t)(x - 1235UL) << 24, x); /* (x-1235)/x in Q24 */
    uint32_t k = 0U;
    while (ratio < (1UL << 23)) {
        ratio <<= 1;
        ++k;
    }
    uint32_t m = ratio; /* [2^23, 2^24) */
    uint32_t z = (uint32_t)udiv64_32(
        (uint64_t)(m - (1UL << 23)) << 20, m + (1UL << 23)); /* Q20 */
    uint32_t z2 = (uint32_t)(((uint64_t)z * z) >> 20);
    uint32_t total = 0U;
    uint32_t cur = z;
    for (uint32_t n = 1UL; n <= 13UL; n += 2UL) {
        total += udiv32(cur, n);
        cur = (uint32_t)(((uint64_t)cur * z2) >> 20);
    }
    uint32_t ln_m_q20 = total * 2UL;
    const uint32_t ln2_q20 = 726817UL; /* round(ln(2) * 2^20) */
    uint32_t neg_q20 = (k + 1UL) * ln2_q20 - ln_m_q20;
    return neg_q20 >> 8; /* Q20 -> Q12 */
}

/* Stock 0x08004b46-0x08004bc0: start RTC/TIM3 and then drive role_r0's
 * sense pin high through the exact cycle-counted GPIOA sequence.  The
 * generic probe_drive() call used in v13 inserted function-call, lookup and
 * loop overhead between the TIM3 start and the pin edge; that extra latency
 * was the entire ~75-79 count (~4x) inductor error.  The instruction sequence
 * below is stock's sequence literally: three literal loads of RAM pointer
 * slots (stock uses 0x200006c8/cc/d0, which sit in free SRAM above our .bss
 * and are initialized before the timers start), the same role-dependent
 * branch paths (35/37/40 cycles), and the same MODER/OTYPER/ODR register
 * writes ending in the ODR high edge.  This keeps the fixed "capture - 58"
 * subtraction exact for every role pair. */
static inline __attribute__((always_inline))
void inductor_start_capture_and_drive(uint8_t role)
{
    /* Initialize the stock GPIO base-address slots before timer start. */
    REG32(0x200006c8UL) = 0x40010800UL; /* GPIOA_MODER */
    REG32(0x200006ccUL) = 0x40010804UL; /* GPIOA_OTYPER */
    REG32(0x200006d0UL) = 0x40010814UL; /* GPIOA_ODR */
    uint32_t role_value = (uint32_t)role;
    __asm__ volatile(
        /* RTC_CFG_A |= 1 */
        "ldr r0, =0x40002410\n\t"
        "ldr r1, [r0]\n\t"
        "movs r2, #1\n\t"
        "orrs r1, r2\n\t"
        "str r1, [r0]\n\t"
        /* TIM3_CR1 |= 1: capture latency reference point */
        "ldr r0, =0x40000400\n\t"
        "ldr r1, [r0]\n\t"
        "orrs r1, r2\n\t"
        "str r1, [r0]\n\t"
        /* Exact stock post-start sequence begins here. */
        "ldr r0, =0x200006c8\n\t"
        "ldr r2, =0x200006cc\n\t"
        "ldr r1, =0x200006d0\n\t"
        "cmp %[role], #0\n\t"
        "beq 1f\n\t"
        "cmp %[role], #1\n\t"
        "beq 2f\n\t"
        "cmp %[role], #2\n\t"
        "beq 3f\n\t"
        "b 5f\n\t"
        /* role 0: PA1 */
        "1:\n\t"
        "ldr r0, [r0]\n\t"
        "ldr r3, [r0]\n\t"
        "movs r4, #12\n\t"
        "bics r3, r4\n\t"
        "adds r3, #4\n\t"
        "str r3, [r0]\n\t"
        "ldr r0, [r2]\n\t"
        "ldr r3, [r0]\n\t"
        "movs r2, #2\n\t"
        "b 4f\n\t"
        /* role 1: PA3 */
        "2:\n\t"
        "ldr r0, [r0]\n\t"
        "ldr r3, [r0]\n\t"
        "movs r4, #192\n\t"
        "bics r3, r4\n\t"
        "adds r3, #64\n\t"
        "str r3, [r0]\n\t"
        "ldr r0, [r2]\n\t"
        "ldr r3, [r0]\n\t"
        "movs r2, #8\n\t"
        "b 4f\n\t"
        /* role 2: PA6 */
        "3:\n\t"
        "ldr r0, [r0]\n\t"
        "ldr r3, [r0]\n\t"
        "movs r4, #3\n\t"
        "lsls r4, r4, #12\n\t"
        "bics r3, r4\n\t"
        "movs r4, #1\n\t"
        "lsls r4, r4, #12\n\t"
        "adds r3, r4\n\t"
        "str r3, [r0]\n\t"
        "ldr r0, [r2]\n\t"
        "ldr r3, [r0]\n\t"
        "movs r2, #64\n\t"
        /* common tail: OTYPER push-pull, then ODR high edge */
        "4:\n\t"
        "bics r3, r2\n\t"
        "str r3, [r0]\n\t"
        "ldr r0, [r1]\n\t"
        "ldr r1, [r0]\n\t"
        "orrs r1, r2\n\t"
        "str r1, [r0]\n\t"
        "5:\n\t"
        :
        : [role] "r"(role_value)
        : "r0", "r1", "r2", "r3", "r4", "cc", "memory");
}

/* Class-1 inductance/time-constant capture using the stock algorithm
 * (0x08004A30): checks the class-1 candidate, prechecks probe discharge,
 * measures comparator/RTC/TIM3 capture on the measured role pair, converts
 * count through the stock response curves, and applies the stock log-based
 * value formula.  Returns true when the dispatch should render the inductor
 * screen (stock dispatch 0x0800786A-0x080078AE selection rules).
 */
bool timed_inductance_candidate(uint8_t role_r0, uint8_t role_r1)
{
    g_measure.ind_value = 0U;
    if (g_measure.rl_count != 1U) {
        return false;
    }
    if (g_measure.rl_value[0] > 21000UL) {
        return false;
    }
    if (g_measure.rl_flag[0] == 1U) {
        /* Stock early-exit: the normal high-resistance formula is not an
         * inductance candidate (this is the 100k resistor case). */
        return false;
    }
    if (role_r0 > 2U || role_r1 > 2U) {
        return false;
    }

    uint32_t rl_value = g_measure.rl_value[0];
    bool high_mode = (rl_value >= 434UL);
    uint32_t base_offset = high_mode ? 7120UL : 320UL;

    probe_configure(0x1000U);
    probe_drive(kProbeSense[role_r0], false);
    if (high_mode) {
        probe_drive(kProbeDriveA[role_r1], false);
    } else {
        probe_drive(kProbeSense[role_r1], false);
    }

    /* Up to 20 precheck samples (stock order: role_r1 sel10, then role_r0
     * sel0); stop early once both sense nodes are low. */
    for (uint32_t i = 0UL; i < 20UL; ++i) {
        uint16_t b = sample_probe_adc(kProbeSense[role_r1], 10U);
        uint16_t a = sample_probe_adc(kProbeSense[role_r0], 0U);
        if (b < 4U && a < 4U) {
            break;
        }
    }
    discharge_probes();
    probe_configure(0x0200U);
    discharge_probes();
    probe_configure(0x0200U);

    g_measure.ind_flags = 1U;
    g_measure.ind_flags |= 2U;
    g_measure.ind_capture = 0U;
    g_measure.ind_timeout = 0U;
    configure_timed_probe_capture(role_r1);

    /* Stock 0x08004b26-0x08004b46: release the second role again after the
     * capture hardware setup, clear pending RTC/TIM3 status, then start
     * RTC/TIM3 and immediately drive role_r0's sense pin high inline. */
    if (high_mode) {
        probe_drive(kProbeDriveA[role_r1], false);
    } else {
        probe_drive(kProbeSense[role_r1], false);
    }
    timing_inductor_prestart();
    inductor_start_capture_and_drive(role_r0);

    uint32_t guard = 0UL;
    while ((g_measure.ind_flags & 2U) != 0U) {
        if (g_measure.ind_timeout > 9521U) {
            break;
        }
        if (++guard > 100000UL) {
            break;
        }
    }
    if ((g_measure.ind_flags & 2U) != 0U) {
        /* Timeout: stop timers and release the probe; no inductor result. */
        timing_capture_stop();
        g_measure.ind_flags = 0U;
        probe_configure(0x1000U);
        return false;
    }

    discharge_probes();
    timing_capture_stop();
    g_measure.ind_flags = (uint8_t)(g_measure.ind_flags & (uint8_t)~3U);
    probe_configure(0x1000U);

    /* Stock reads the combined 32-bit capture word (capture in the low
     * halfword, TIM3 overflow count in the high halfword), subtracts the
     * fixed 58-tick code-path latency, and stores/applies it as 32-bit. */
    uint32_t adjusted = ((uint32_t)g_measure.ind_timeout << 16)
                       | ((uint32_t)g_measure.ind_capture & 0xffffUL);
    if (adjusted < 58UL) {
        return false;
    }
    adjusted -= 58UL;
    if (adjusted < 142UL) {
        return false;
    }
    if (adjusted > 6000UL && high_mode) {
        return false;
    }
    if (adjusted > 9000UL && !high_mode) {
        return false;
    }

    /* X = ADC_scale * base_offset / (rl_value + base_offset + 320) */
    uint32_t denom = rl_value + base_offset + 320UL;
    uint32_t x_val = udiv32((uint32_t)adc_get_scale() * base_offset, denom);
    if (x_val <= 1235UL) {
        return false;
    }
    uint32_t neg_log_q12 = ind_log_neg_q12(x_val);
    if (neg_log_q12 == 0U) {
        return false;
    }

    const uint16_t *bp = high_mode ? g_ind_curve_high_bp : g_ind_curve_low_bp;
    const int32_t *curve_q8 = high_mode ? g_ind_curve_high_q8 : g_ind_curve_low_q8;
    uint32_t curve_count = high_mode ? IND_CURVE_HIGH_COUNT : IND_CURVE_LOW_COUNT;
    int32_t response_q8 = ind_curve_interp(bp, curve_q8, curve_count, adjusted);

    /* (adjusted * 20.833333...) in Q8, exact 125/6 = 20.833... */
    uint32_t capture_term_q8 = udiv32(adjusted * 32000UL, 6UL);
    int32_t term_q8 = (int32_t)capture_term_q8 - response_q8;
    if (term_q8 <= 0) {
        return false;
    }

    /* result = term * (rl+offset+320) / (1000 * -ln(1-1235/X))
     * term_q8 = term*256, neg_log_q12 = -ln * 4096, so denominator factor is
     * (256*1000/4096) * neg_log_q12 = 62.5 * neg_log_q12. */
    uint32_t log_denom = (neg_log_q12 * 125UL) >> 1;
    if (log_denom == 0U) {
        return false;
    }
    uint64_t product = lmul64((uint64_t)(uint32_t)term_q8, denom);
    g_measure.ind_value = (uint32_t)udiv64_32(product, log_denom);

    uint32_t ind_value = g_measure.ind_value;
    if (ind_value == 0UL) {
        return false;
    }
    if (ind_value >= 20000UL) {
        return true;
    }
    if (ind_value >= 300UL) {
        return rl_value < 250UL;
    }
    return rl_value < 50UL;
}

/* Acquisition and post-processing that used to happen inside the renderer's
 * dispatch switch.  Keeping it here means the LCD and a future PC link share
 * exactly the same measured data; rendering becomes a pure switch on
 * g_measure.dispatch_kind. */
static uint8_t fet_jfet_kind(uint16_t flags)
{
    if ((flags & 0x20U) != 0U) {
        return DISPATCH_JFET_N;
    }
    if ((flags & 0x10U) != 0U) {
        return DISPATCH_JFET_P;
    }
    return DISPATCH_UNKNOWN;
}

void measure_dispatch_acquire(void)
{
    uint8_t kind = DISPATCH_UNKNOWN;

    switch (g_measure.class_id) {
    case CLS_RL:
        if (g_measure.rl_count == 1U) {
            uint8_t role0 = (uint8_t)(g_measure.rl_role_r0[0] & 0xffU);
            uint8_t role1 = (uint8_t)(g_measure.rl_role_r1[0] & 0xffU);
            (void)timed_inductance_candidate(role0, role1);
            uint32_t ind = g_measure.ind_value;
            uint32_t rl = g_measure.rl_value[0];
            bool use_inductor;
            if (ind == 0UL) {
                use_inductor = false;
            } else if (ind >= 20000UL) {
                use_inductor = true;
            } else if (ind < 300UL) {
                use_inductor = (rl < 50UL);
            } else {
                use_inductor = (rl < 250UL);
            }
            kind = use_inductor ? DISPATCH_INDUCTOR : DISPATCH_RESISTANCE;
        } else if (g_measure.rl_count == 3U) {
            kind = DISPATCH_DUAL_RESISTANCE;
        }
        break;
    case CLS_DIODE:
        if (g_measure.diode_count == 1U) {
            uint8_t role_r8 = (uint8_t)(g_measure.diode_role8[0] & 0xffU);
            uint8_t role_r9 = (uint8_t)(g_measure.diode_role9[0] & 0xffU);
            uint32_t ir = 0UL;
            for (uint32_t i = 0UL; i < 20UL; ++i) {
                ir = class3_ir_value_helper(role_r8, role_r9);
                if (ir != 0UL) {
                    break;
                }
            }
            g_measure.acq_state = 2U;
            g_measure.dispatch_arg0 = (uint16_t)ir;
            g_measure.dispatch_arg1 = class3_cap_value_helper(role_r8, role_r9);
            kind = DISPATCH_DIODE;
        } else if (g_measure.diode_count == 2U ||
                   g_measure.diode_count == 3U) {
            if (g_measure.diode_count == 3U) {
                uint8_t max_i = 0U;
                uint16_t max_v = 0U;
                for (uint8_t i = 0U; i < 3U; ++i) {
                    uint16_t v = g_measure.diode_value[i];
                    if (v > max_v) {
                        max_v = v;
                        max_i = i;
                    }
                }
                g_measure.diode_role9[max_i] = 0U;
                g_measure.diode_role8[max_i] = 0U;
                g_measure.diode_value[max_i] = 0U;
            }
            kind = DISPATCH_DUAL_DIODE;
        }
        break;
    case CLS_BJT:
        if (g_measure.flags == 13U) {
            if (g_measure.res754[2] > 10000UL) {
                g_measure.res754[2] -= 10000UL;
            }
            kind = DISPATCH_NPN;
        } else if (g_measure.flags == 14U) {
            if (g_measure.res770[2] > 10000UL) {
                g_measure.res770[2] -= 10000UL;
            }
            kind = DISPATCH_PNP;
        }
        break;
    case CLS_FET: {
        uint16_t flags = g_measure.flags;
        if ((flags & 0x08U) != 0U) {
            kind = fet_jfet_kind(flags);
        } else if ((flags & 0x02U) != 0U) {
            if ((flags & 0x40U) != 0U) {
                kind = fet_jfet_kind(flags);
            } else if ((flags & 0x80U) != 0U) {
                discharge_probes();
                if ((flags & 0x20U) != 0U) {
                    measurement_pair_timing(g_measure.roles754[0],
                                            g_measure.roles754[2], 0U);
                    g_measure.acq_state = 2U;
                    kind = DISPATCH_MOSFET_N;
                } else if ((flags & 0x10U) != 0U) {
                    measurement_pair_timing(g_measure.roles770[0],
                                            g_measure.roles770[2], 0U);
                    kind = DISPATCH_MOSFET_P;
                }
            }
        } else if ((flags & 0x04U) != 0U) {
            discharge_probes();
            if ((flags & 0x20U) != 0U) {
                measurement_pair_timing(g_measure.roles754[0],
                                        g_measure.roles754[2], 0U);
                g_measure.acq_state = 2U;
                kind = DISPATCH_IGBT_N;
            } else if ((flags & 0x10U) != 0U) {
                measurement_pair_timing(g_measure.roles770[0],
                                        g_measure.roles770[2], 0U);
                kind = DISPATCH_IGBT_P;
            }
        }
        break;
    }
    case CLS_SCR:
        kind = DISPATCH_SCR;
        break;
    case CLS_TRIAC:
        kind = DISPATCH_TRIAC;
        break;
    case CLS_CAP:
        acquire_esr((uint8_t)(g_measure.timing_role_r0 & 0xffUL),
                    (uint8_t)(g_measure.timing_role_r1 & 0xffUL));
        acquire_voltage_loss((uint8_t)(g_measure.timing_role_r0 & 0xffUL),
                             (uint8_t)(g_measure.timing_role_r1 & 0xffUL));
        kind = DISPATCH_CAPACITOR;
        break;
    case CLS_IDENT_1:
    case CLS_IDENT_2:
        kind = DISPATCH_MEASURING;
        break;
    case CLS_ZENER:
        kind = DISPATCH_ZENER;
        break;
    default:
        break;
    }

    g_measure.dispatch_kind = kind;
}
