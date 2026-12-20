/* Experimental bit-banged DHT11/DHT22 reader on socket pins 1/2/3.
 *
 * Each socket role has two drive pins and one sense pin:
 *   role 0 (pin 1): drive A PA4,  drive B PA5,  sense PA1
 *   role 1 (pin 2): drive A PA7,  drive B PB1,  sense PA3
 *   role 2 (pin 3): drive A PB2,  drive B PB10, sense PA6
 * The pinout is selected at runtime because 3-pin DHT modules use different
 * VDD/DATA/GND orders; manual.c autodetects it across the six permutations.
 */
#include "dht.h"

#include "board.h"
#include "probe.h"
#include "regs.h"

static const uint16_t kDriveA[3] = {16U, 128U, 4U};    /* PA4/PA7/PB2 */
static const uint16_t kDriveB[3] = {32U, 256U, 1024U}; /* PA5/PB1/PB10 */
static const uint16_t kSense[3] = {2U, 8U, 64U};       /* PA1/PA3/PA6 */
static const uint32_t kSenseMask[3] = {1UL << 1, 1UL << 3, 1UL << 6};

static const dht_pinout_t kCandidates[DHT_PINOUT_CANDIDATES] = {
    {0U, 1U, 2U}, /* pin1 VDD, pin2 DATA, pin3 GND */
    {1U, 2U, 0U}, /* pin1 GND, pin2 VDD,  pin3 DATA */
    {2U, 1U, 0U}, /* pin1 GND, pin2 DATA, pin3 VDD */
    {0U, 2U, 1U}, /* pin1 VDD, pin2 GND,  pin3 DATA */
    {1U, 0U, 2U}, /* pin1 DATA, pin2 VDD, pin3 GND */
    {2U, 0U, 1U}  /* pin1 DATA, pin2 GND, pin3 VDD */
};

static uint8_t g_vdd_role;
static uint8_t g_data_role;
static uint8_t g_gnd_role;
static uint8_t g_active;
static uint16_t g_bit_widths[40];

static bool data_high(void)
{
    return (GPIOA_IDR & kSenseMask[g_data_role]) != 0UL;
}

/* Free-running SysTick at HCLK/8 (48 MHz / 8 = 6 MHz -> 6 ticks/us).  Only
 * used during one DHT read; lcr_delay_ms/lcd reconfigure SysTick as needed. */
static void dht_timer_start(void)
{
    SYSTICK_CTRL = 0;
    SYSTICK_LOAD = 0x00ffffffUL;
    SYSTICK_VAL = 0;
    (void)SYSTICK_CTRL;
    SYSTICK_CTRL = 1; /* ENABLE, CLKSOURCE=0 (external HCLK/8) */
}

static uint32_t dht_ticks(void)
{
    return (0x00ffffffUL - (SYSTICK_VAL & 0x00ffffffUL)) & 0x00ffffffUL;
}

static uint32_t dht_elapsed(uint32_t start)
{
    return (dht_ticks() - start) & 0x00ffffffUL;
}

/* Wait while the line equals `level`; success when it changes. */
static bool wait_while(bool level, uint32_t timeout_us)
{
    uint32_t start = dht_ticks();
    uint32_t limit = timeout_us * 6UL;
    while (data_high() == level) {
        if (dht_elapsed(start) > limit) {
            return false;
        }
    }
    return true;
}

bool dht_pinout_candidate(uint8_t index, dht_pinout_t *out)
{
    if (out == 0 || index >= DHT_PINOUT_CANDIDATES) {
        return false;
    }
    *out = kCandidates[index];
    return true;
}

bool dht_power_on(const dht_pinout_t *pinout)
{
    if (pinout == 0 || pinout->vdd > 2U || pinout->data > 2U || pinout->gnd > 2U
        || pinout->vdd == pinout->data || pinout->vdd == pinout->gnd
        || pinout->data == pinout->gnd) {
        return false;
    }
    g_vdd_role = pinout->vdd;
    g_data_role = pinout->data;
    g_gnd_role = pinout->gnd;

    probe_configure(0x1000U); /* start with every probe pin analog */
    /* Drive ALL THREE paths of the VDD and GND roles in parallel.  Each socket
     * role reaches its pin through frontend series resistors; using drive A,
     * drive B and the sense pin together lowers the source/sink impedance so
     * the DHT's mA supply pulse has the best chance of staying in regulation. */
    probe_drive(kDriveA[g_vdd_role], true);
    probe_drive(kDriveB[g_vdd_role], true);
    probe_drive(kSense[g_vdd_role], true);
    probe_drive(kDriveA[g_gnd_role], false);
    probe_drive(kDriveB[g_gnd_role], false);
    probe_drive(kSense[g_gnd_role], false);
    /* Release DATA: keep the ADC sense pin floating (no internal pull-up, so
     * it cannot fight the sensor pulling low through the frontend resistor)
     * and use the two drive pins as weak internal pull-ups instead. */
    probe_configure_input_float(kSense[g_data_role]);
    probe_configure_input_pullup(kDriveA[g_data_role]);
    probe_configure_input_pullup(kDriveB[g_data_role]);
    g_active = 1U;
    return true;
}

void dht_power_off(void)
{
    /* Return all probe pins to analog to stop sourcing/sinking current. */
    probe_configure(0x1000U);
    g_active = 0U;
}

bool dht_read(uint8_t out[5], dht_status_t *status, bool strong_pullup)
{
    if (out == 0 || status == 0) {
        return false;
    }
    *status = DHT_TIMEOUT;
    for (uint32_t i = 0U; i < 5U; ++i) {
        out[i] = 0U;
    }
    if (g_active == 0U) {
        return false;
    }

    /* Start signal: pull DATA low for >=18 ms using all three frontend paths
     * (strongest sink through the series resistors), then release the sense
     * pin floating and the two drive pins as weak pull-ups, and wait for the
     * 80 us low + 80 us high response. */
    probe_drive(kDriveA[g_data_role], false);
    probe_drive(kDriveB[g_data_role], false);
    probe_drive(kSense[g_data_role], false);
    lcr_delay_ms(20U); /* DHT11 requires >=18 ms; DHT22 accepts this */
    if (strong_pullup) {
        probe_configure_input_pullup(kSense[g_data_role]);
    } else {
        probe_configure_input_float(kSense[g_data_role]);
    }
    probe_configure_input_pullup(kDriveA[g_data_role]);
    probe_configure_input_pullup(kDriveB[g_data_role]);
    dht_timer_start();

    if (!wait_while(true, 300U)) {       /* sensor should pull the line low */
        return false;
    }
    if (!wait_while(false, 200U)) {      /* 80 us low response */
        return false;
    }
    if (!wait_while(true, 200U)) {       /* 80 us high response */
        return false;
    }

    for (uint32_t i = 0U; i < 40U; ++i) {
        if (!wait_while(false, 200U)) {  /* wait until start of high pulse */
            return false;
        }
        uint32_t t0 = dht_ticks();
        if (!wait_while(true, 200U)) {   /* wait until end of high pulse */
            return false;
        }
        uint32_t width = dht_elapsed(t0);
        g_bit_widths[i] = (uint16_t)((width > 0xffffUL) ? 0xffffU : width);
    }
    /* Adaptive threshold: DHT bit high pulses are short (~26-28 us) or long
     * (~70 us); slower clocks/3.3 V DHT11s can stretch both.  Split between
     * observed min/max when both bit classes are present, else classify by the
     * nominal ~60 us boundary. */
    uint16_t min_w = 0xffffU;
    uint16_t max_w = 0U;
    for (uint32_t i = 0U; i < 40U; ++i) {
        uint16_t w = g_bit_widths[i];
        if (w < min_w) {
            min_w = w;
        }
        if (w > max_w) {
            max_w = w;
        }
    }
    bool spread = (uint32_t)max_w > (uint32_t)min_w + 90UL
               && (uint32_t)max_w * 3UL > (uint32_t)min_w * 4UL;
    uint16_t threshold = spread
        ? (uint16_t)(((uint32_t)min_w + (uint32_t)max_w) / 2UL)
        : 360U; /* ~60 us at 6 MHz */
    uint8_t bytes[5] = {0U, 0U, 0U, 0U, 0U};
    for (uint32_t i = 0U; i < 40U; ++i) {
        uint8_t bit = (g_bit_widths[i] > threshold) ? 1U : 0U;
        bytes[i / 8U] = (uint8_t)((bytes[i / 8U] << 1) | bit);
    }

    for (uint32_t i = 0U; i < 5U; ++i) {
        out[i] = bytes[i];
    }
    if ((uint8_t)(bytes[0] + bytes[1] + bytes[2] + bytes[3]) != bytes[4]) {
        *status = DHT_CHECKSUM;
        return false;
    }
    *status = DHT_OK;
    return true;
}
