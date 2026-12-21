#include "probe.h"
#include "adc.h"
#include "board.h"
#include "inputs.h"
#include "math.h"
#include "measure.h"

probe_roles_t g_probe_roles;

/* Stock selector code -> physical MCU pin. */
typedef struct {
    uint16_t code;
    uint8_t port; /* 0 = GPIOA, 1 = GPIOB */
    uint8_t pin;
} probe_map_t;

static const probe_map_t kProbeMap[] = {
    {2U,    0U, 1U},  /* sense role 0: PA1 */
    {8U,    0U, 3U},  /* sense role 1: PA3 */
    {64U,   0U, 6U},  /* sense role 2: PA6 */
    {16U,   0U, 4U},  /* drive A role 0: PA4 */
    {32U,   0U, 5U},  /* drive A role 1: PA5 */
    {128U,  0U, 7U},  /* drive A role 2: PA7 */
    {4U,    1U, 2U},  /* drive B role 2: PB2 */
    {256U,  1U, 1U},  /* drive B role 1: PB1 */
    {1024U, 1U, 10U}, /* drive B role 0: PB10 */
};

/* GPIO register blocks in stock logical order (drive A/B/sense). */
static volatile uint32_t *gpio_moder(uint8_t port)
{
    return (port == 0U) ? &GPIOA_MODER : &GPIOB_MODER;
}
static volatile uint32_t *gpio_otyper(uint8_t port)
{
    return (port == 0U) ? &GPIOA_OTYPER : &GPIOB_OTYPER;
}
static volatile uint32_t *gpio_odr(uint8_t port)
{
    return (port == 0U) ? &GPIOA_ODR : &GPIOB_ODR;
}
static volatile uint32_t *gpio_pupdr(uint8_t port)
{
    return (port == 0U) ? &GPIOA_PUPDR : &GPIOB_PUPDR;
}

/* Selector codes are fixed powers of two; use a direct switch instead of a
 * linear search because probe_configure/probe_drive run on every sample. */
static const probe_map_t *probe_lookup(uint16_t code)
{
    uint32_t index;
    switch (code) {
    case 2U:    index = 0U; break; /* PA1  sense 0 */
    case 8U:    index = 1U; break; /* PA3  sense 1 */
    case 64U:   index = 2U; break; /* PA6  sense 2 */
    case 16U:   index = 3U; break; /* PA4  drive A 0 */
    case 32U:   index = 4U; break; /* PA5  drive A 1 */
    case 128U:  index = 5U; break; /* PA7  drive A 2 */
    case 4U:    index = 6U; break; /* PB2  drive B 2 */
    case 256U:  index = 7U; break; /* PB1  drive B 1 */
    case 1024U: index = 8U; break; /* PB10 drive B 0 */
    default: return 0;
    }
    return &kProbeMap[index];
}

static void pin_set_mode(const probe_map_t *p, uint32_t mode)
{
    volatile uint32_t *moder = gpio_moder(p->port);
    uint32_t shift = (uint32_t)p->pin * 2UL;
    uint32_t mask = 3UL << shift;
    *moder = (*moder & ~mask) | ((mode & 3UL) << shift);
}

static void pin_set_pupd(const probe_map_t *p, uint32_t mode)
{
    volatile uint32_t *pupdr = gpio_pupdr(p->port);
    uint32_t shift = (uint32_t)p->pin * 2UL;
    uint32_t mask = 3UL << shift;
    *pupdr = (*pupdr & ~mask) | ((mode & 3UL) << shift);
}

static void pin_drive_level(const probe_map_t *p, bool high)
{
    pin_set_mode(p, 1UL); /* output */
    *gpio_otyper(p->port) &= ~(1UL << p->pin);
    if (high) {
        *gpio_odr(p->port) |= (1UL << p->pin);
    } else {
        *gpio_odr(p->port) &= ~(1UL << p->pin);
    }
}

const uint16_t kProbeDriveA[3] = {16U, 128U, 4U};    /* 0x0800EE50 */
const uint16_t kProbeDriveB[3] = {32U, 256U, 1024U}; /* 0x0800EE5C */
const uint16_t kProbeSense[3]  = {2U, 8U, 64U};      /* 0x0800EE68 */

void configure_probe_roles(uint8_t r0, uint8_t r1, uint8_t r2)
{
    g_probe_roles.role_r2 = r2;
    g_probe_roles.role_r1 = r1;
    g_probe_roles.role_r0 = r0;

    g_probe_roles.pins[PR_DRIVE_A_R2] = kProbeDriveA[r2];
    g_probe_roles.pins[PR_DRIVE_A_R1] = kProbeDriveA[r1];
    g_probe_roles.pins[PR_DRIVE_A_R0] = kProbeDriveA[r0];
    g_probe_roles.pins[PR_DRIVE_B_R2] = kProbeDriveB[r2];
    g_probe_roles.pins[PR_DRIVE_B_R1] = kProbeDriveB[r1];
    g_probe_roles.pins[PR_DRIVE_B_R0] = kProbeDriveB[r0];
    g_probe_roles.pins[PR_SENSE_R2]   = kProbeSense[r2];
    g_probe_roles.pins[PR_SENSE_R1]   = kProbeSense[r1];
    g_probe_roles.pins[PR_SENSE_R0]   = kProbeSense[r0];
}

static void configure_pin_code(uint16_t code, uint32_t mode)
{
    const probe_map_t *p = probe_lookup(code);
    if (p != 0) {
        pin_set_mode(p, mode);
    }
}

void probe_configure(uint16_t code)
{
    /* Aggregate selectors used throughout the stock acquisition code. */
    if (code == 0x1000U) {
        static const uint16_t all[] = {2, 8, 64, 16, 32, 128, 4, 256, 1024};
        for (uint32_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i) {
            configure_pin_code(all[i], 3UL);
            pin_set_pupd(probe_lookup(all[i]), 0UL);
        }
        return;
    }
    if (code == 0x0800U) {
        static const uint16_t drive[] = {16, 32, 128, 4, 256, 1024};
        for (uint32_t i = 0; i < sizeof(drive) / sizeof(drive[0]); ++i) {
            configure_pin_code(drive[i], 3UL);
        }
        return;
    }
    if (code == 0x0200U) {
        static const uint16_t sense[] = {2, 8, 64};
        for (uint32_t i = 0; i < sizeof(sense) / sizeof(sense[0]); ++i) {
            configure_pin_code(sense[i], 3UL);
        }
        return;
    }
    if (code == 100U) {
        static const uint16_t drive[] = {16, 32, 128, 4, 256, 1024};
        for (uint32_t i = 0; i < sizeof(drive) / sizeof(drive[0]); ++i) {
            configure_pin_code(drive[i], 2UL);
        }
        return;
    }
    configure_pin_code(code, 3UL);
}

void probe_configure_input(uint16_t code)
{
    configure_pin_code(code, 0UL);
}

/* Input helpers for non-measurement bit-banged use (e.g. DHT sensor) and
 * the weak-pull battery measurement.  PUPDR modes: 00 float, 01 up, 10 down. */
static void configure_input_pull(uint16_t code, uint32_t pupd)
{
    const probe_map_t *p = probe_lookup(code);
    if (p != 0) {
        pin_set_mode(p, 0UL);
        pin_set_pupd(p, pupd);
    }
}

void probe_configure_input_pullup(uint16_t code)
{
    configure_input_pull(code, 1UL);
}

void probe_configure_input_float(uint16_t code)
{
    configure_input_pull(code, 0UL);
}

void probe_drive(uint16_t code, bool high)
{
    if (code == 0x0200U) {
        static const uint16_t sense[] = {2, 8, 64};
        for (uint32_t i = 0; i < sizeof(sense) / sizeof(sense[0]); ++i) {
            const probe_map_t *p = probe_lookup(sense[i]);
            if (p != 0) {
                pin_drive_level(p, high);
            }
        }
        return;
    }
    if (code == 0x0800U) {
        static const uint16_t drive[] = {16, 32, 128, 4, 256, 1024};
        for (uint32_t i = 0; i < sizeof(drive) / sizeof(drive[0]); ++i) {
            const probe_map_t *p = probe_lookup(drive[i]);
            if (p != 0) {
                pin_drive_level(p, high);
            }
        }
        return;
    }
    if (code == 0x1000U) {
        static const uint16_t all[] = {2, 8, 64, 16, 32, 128, 4, 256, 1024};
        for (uint32_t i = 0; i < sizeof(all) / sizeof(all[0]); ++i) {
            const probe_map_t *p = probe_lookup(all[i]);
            if (p != 0) {
                pin_drive_level(p, high);
            }
        }
        return;
    }
    const probe_map_t *p = probe_lookup(code);
    if (p != 0) {
        pin_drive_level(p, high);
    }
}

void drive_probe_and_settle(uint16_t code, uint32_t delay_ms)
{
    probe_drive(code, true);
    lcr_delay_ms(delay_ms);
    probe_configure(0x0800U);
}

/* Blocking settle delay used by the stock sample helper.  Pump the 5 ms
 * button sampler while a manual function is waiting so long MODE presses
 * still reach the menu instead of being starved by measurement delays. */
static void sample_delay(uint32_t ms)
{
    while (ms >= 5U) {
        lcr_delay_ms(5U);
        inputs_tick_5ms();
        ms -= 5U;
    }
    if (ms != 0U) {
        lcr_delay_ms(ms);
    }
}

uint16_t sample_probe_adc(uint16_t code, uint8_t delay_selector)
{
    if (delay_selector > 5U) {
        /* Stock: nonzero selector subtracts 5 and waits that many ms.
         * Selectors in use are 5/10/20/25; saturate below 5 defensively. */
        sample_delay((uint32_t)(uint8_t)(delay_selector - 5U));
    }

    /* Stock 0x08006604 clears bit 0 of ADC+0x54 before configuring channel. */
    ADC_STS2 &= ~1UL;

    uint8_t channel = 0U;
    if (code == 2U) {
        channel = 1U;
    } else if (code == 8U) {
        channel = 3U;
    } else if (code == 64U) {
        channel = 6U;
    }

    adc_configure_channel(channel, 1U, 13U);
    (void)adc_convert_once(); /* discard first conversion */
    sample_delay(5U);

    uint32_t sum = 0;
    uint8_t count = g_measure.sample_count;
    if (count == 0U) {
        count = 1U;
    }
    for (uint8_t i = 0; i < count; ++i) {
        sum += adc_convert_once();
    }
    uint32_t average = udiv32(sum, count);
    uint32_t product = average * (uint32_t)adc_get_scale();
    return (uint16_t)((product >> 12) & 0xffffUL);
}

/* Discharge the probes; when detect_battery is true also run the stock
 * 500-sample external-voltage check (calibration only).  Explicit Extras
 * Battery uses the separate weak-pull measurement below. */
static void discharge_core(bool cancelable, bool detect_battery)
{
    uint16_t limit = detect_battery ? 500U : 64U;
    if (detect_battery && g_measure.class_id == (uint8_t)CLS_BATTERY) {
        return;
    }

    uint16_t attempts = 0;
    for (;;) {
        if (cancelable && measure_cancel_poll()) {
            goto cancelled;
        }
        probe_configure(0x1000U);
        probe_drive(0x0800U, false);

        uint16_t a = sample_probe_adc(2U, 0U);
        uint16_t b = sample_probe_adc(8U, 0U);
        uint16_t c = sample_probe_adc(64U, 0U);

        if (a < 4U && b < 4U && c < 4U) {
            probe_configure(0x0200U);
            probe_configure(0x0800U);
        }
        if (a < 1000U) {
            probe_drive(2U, false);
        }
        if (b < 1000U) {
            probe_drive(8U, false);
        }
        if (c < 1000U) {
            probe_drive(64U, false);
        }

        uint16_t count = 0U;
        uint16_t d = 0U, e = 0U, f = 0U;
        for (;;) {
            if (cancelable && measure_cancel_poll()) {
                goto cancelled;
            }
            d = sample_probe_adc(2U, 20U);
            e = sample_probe_adc(8U, 0U);
            f = sample_probe_adc(64U, 0U);

            if (d < 1300U) {
                probe_drive(2U, false);
            }
            if (e < 1300U) {
                probe_drive(8U, false);
            }
            if (f < 1300U) {
                probe_drive(64U, false);
            }
            if (d < 6U && e < 6U && f < 6U) {
                break;
            }
            ++count;
            if (count >= limit) {
                break;
            }
        }

        if (count == 0U) {
            probe_configure(0x1000U);
            return;
        }
        if (count >= limit) {
            if (detect_battery) {
                break;
            }
            probe_configure(0x1000U);
            return;
        }

        /* Stock waits count milliseconds before retrying the discharge. */
        for (uint16_t i = 0U; i < count; ++i) {
            if ((i & 0x0fU) == 0U && cancelable && measure_cancel_poll()) {
                goto cancelled;
            }
            lcr_delay_ms(1U);
        }
        ++attempts;
        if (attempts >= 10U) {
            probe_configure(0x1000U);
            return;
        }
    }

    if (cancelable && measure_cancelled()) {
        goto cancelled;
    }

    /* External voltage/battery detection path. */
    uint16_t v1 = sample_probe_adc(2U, 20U);
    uint16_t v2 = sample_probe_adc(8U, 0U);
    uint16_t v3 = sample_probe_adc(64U, 0U);

    uint8_t source = 0U;
    uint16_t best = v1;
    if (v2 > best) {
        best = v2;
        source = 1U;
    }
    if (v3 > best) {
        best = v3;
        source = 2U;
    }
    g_measure.battery_source = source;
    g_measure.battery_value = best;

    probe_drive(0x0800U, true);
    uint16_t v1b = sample_probe_adc(2U, 20U);
    uint16_t v2b = sample_probe_adc(8U, 0U);
    uint16_t v3b = sample_probe_adc(64U, 0U);
    probe_configure(0x1000U);

    switch (source) {
    case 0U:
        g_measure.battery_polarity = (v2b > v3b) ? 1U : 2U;
        break;
    case 1U:
        g_measure.battery_polarity = (v1b > v3b) ? 0U : 2U;
        break;
    case 2U:
        g_measure.battery_polarity = (v1b > v2b) ? 0U : 1U;
        break;
    default:
        break;
    }
    g_measure.class_id = (uint8_t)CLS_BATTERY;
    return;
cancelled:
    probe_configure(0x1000U);
}

void discharge_probes(bool cancelable)
{
    discharge_core(cancelable, false);
}

void discharge_and_check_probes(bool cancelable)
{
    discharge_core(cancelable, true);
}

static void configure_role_pulls(uint8_t role, uint32_t pupd)
{
    configure_input_pull(kProbeDriveA[role], pupd);
    configure_input_pull(kProbeDriveB[role], pupd);
}

bool measure_external_battery(bool cancelable)
{
    /* No push-pull drive is ever enabled here: internal ~40k pull-downs
     * provide a gentle ground reference (tens of uA), so connecting or
     * measuring a battery cannot spark, heat it or pull its voltage down. */
    probe_configure(0x1000U);
    for (uint8_t role = 0U; role < 3U; ++role) {
        configure_role_pulls(role, 2UL); /* pull-down */
    }
    if ((cancelable && measure_cancel_poll())) {
        probe_configure(0x1000U);
        return false;
    }
    uint16_t v1 = sample_probe_adc(2U, 20U);
    uint16_t v2 = sample_probe_adc(8U, 0U);
    uint16_t v3 = sample_probe_adc(64U, 0U);
    uint8_t source = 0U;
    uint16_t best = v1;
    if (v2 > best) {
        best = v2;
        source = 1U;
    }
    if (v3 > best) {
        best = v3;
        source = 2U;
    }
    if (best < 100U) {
        probe_configure(0x1000U);
        return false;
    }
    g_measure.battery_source = source;
    g_measure.battery_value = best;

    /* Identify the negative terminal: weakly pull up one of the other two
     * pins.  A floating pin rises high; the battery-negative pin stays low. */
    uint8_t test_role = (source == 0U) ? 1U : 0U;
    uint8_t other_role = (source == 2U) ? 1U : 2U;
    configure_role_pulls(test_role, 1UL);
    if (sample_probe_adc(kProbeSense[test_role], 20U) > 500U) {
        test_role = other_role;
    }
    g_measure.battery_polarity = test_role;
    g_measure.class_id = (uint8_t)CLS_BATTERY;
    probe_configure(0x1000U);
    return true;
}
