/* N32G032 ADC1 driver for the read-only measurement paths.
 * Register sequences mirror stock v1.2.0:
 *   adc_init           0x08002384 (battery-path registers used by early bring-up)
 *   adc_configure_channel 0x0800222C
 *   adc_average_scaled 0x080022D0
 *   sample_probe_adc   0x08006604 (uses these helpers)
 */
#include "adc.h"
#include "board.h"
#include "math.h"

/* Stock initial 0x134C (4940). Stored in .bss so the firmware has no
 * initialized writable data segment; reset sets it before first use. */
static uint16_t g_adc_scale;

void adc_set_scale(uint16_t scale)
{
    if (scale != 0U) {
        g_adc_scale = scale;
    }
}

uint16_t adc_get_scale(void)
{
    return (g_adc_scale != 0U) ? g_adc_scale : 4940U;
}

void adc_init_safe(void)
{
    if (g_adc_scale == 0U) {
        g_adc_scale = 4940U;
    }
    RCC_AHBENR |= 0x1000UL;

    uint32_t v = RCC_ADC_CFG;
    v = (v & ~0xfc00UL) | 0x3800UL;
    RCC_ADC_CFG = v;
    v &= ~0x1f0UL;
    v &= ~0x0fUL;
    v |= 5UL;
    RCC_ADC_CFG = v;

    ADC_CTRL1 &= ~0x100UL; /* stock sub_08002340 clears bit 8 only */
    ADC_CTRL2 = (ADC_CTRL2 & 0xfff1f7fdUL) | 0x000e0000UL;
    ADC_SEQ1 &= ~0x00f00000UL;
    ADC_CTRL2 |= 1UL;

    bool ready = false;
    for (uint32_t n = 0; n < 0x20000UL; ++n) {
        if ((ADC_STS2 & ADC_STS2_READY) != 0UL) {
            ready = true;
            break;
        }
    }
    if (!ready) {
        return;
    }
    for (uint32_t n = 0; n < 0x20000UL; ++n) {
        if ((ADC_STS2 & ADC_STS2_CLEAR) == 0UL) {
            break;
        }
    }
}

/* Configure sample-time slot for channel and regular-sequence channel rank. */
void adc_configure_channel(uint8_t channel, uint8_t rank, uint8_t sample_selector)
{
    if (rank == 0U || channel > 19U) {
        return; /* invalid sequence slot; avoid (rank-1) underflow/UB */
    }
    uint32_t shift;
    if (channel > 15U) {
        shift = (uint32_t)(channel - 16U) * 4UL;
        uint32_t mask = 0x0fUL << shift;
        ADC_TIME_HI = (ADC_TIME_HI & ~mask) | ((uint32_t)sample_selector << shift);
    } else if (channel > 7U) {
        shift = (uint32_t)(channel - 8U) * 4UL;
        uint32_t mask = 0x0fUL << shift;
        ADC_TIME_MID = (ADC_TIME_MID & ~mask) | ((uint32_t)sample_selector << shift);
    } else {
        shift = (uint32_t)channel * 4UL;
        uint32_t mask = 0x0fUL << shift;
        ADC_TIME_LO = (ADC_TIME_LO & ~mask) | ((uint32_t)sample_selector << shift);
    }

    if (rank < 7U) {
        shift = (uint32_t)(rank - 1U) * 5UL;
        uint32_t mask = 0x1fUL << shift;
        ADC_SEQ3 = (ADC_SEQ3 & ~mask) | ((uint32_t)channel << shift);
    } else if (rank < 13U) {
        shift = (uint32_t)(rank - 7U) * 5UL;
        uint32_t mask = 0x1fUL << shift;
        ADC_SEQ2 = (ADC_SEQ2 & ~mask) | ((uint32_t)channel << shift);
    } else {
        shift = (uint32_t)(rank - 13U) * 5UL;
        uint32_t mask = 0x1fUL << shift;
        ADC_SEQ1 = (ADC_SEQ1 & ~mask) | ((uint32_t)channel << shift);
    }
}

static bool adc_start_wait_clear_internal(void)
{
    ADC_CTRL2 |= ADC_SWSTART;
    for (uint32_t n = 0; n < 0x20000UL; ++n) {
        if ((ADC_STS & ADC_STS_ENDC) != 0UL) {
            uint32_t status = ADC_STS;
            ADC_STS = status & ~ADC_STS_ENDC;
            return true;
        }
    }
    return false;
}

void adc_start_conversion(void)
{
    ADC_CTRL2 |= ADC_SWSTART;
}

void adc_wait_endc_clear(void)
{
    for (uint32_t n = 0; n < 0x20000UL; ++n) {
        if ((ADC_STS & ADC_STS_ENDC) != 0UL) {
            uint32_t status = ADC_STS;
            ADC_STS = status & ~ADC_STS_ENDC;
            return;
        }
    }
}

void adc_start_wait_clear(void)
{
    adc_start_conversion();
    adc_wait_endc_clear();
}

uint32_t adc_read_data_word(void)
{
    return ADC_DAT;
}

uint16_t adc_convert_once(void)
{
    if (!adc_start_wait_clear_internal()) {
        return 0;
    }
    return (uint16_t)(ADC_DAT & 0xffffUL);
}

uint16_t adc_average_scaled(uint8_t channel, uint8_t sample_selector, uint8_t count)
{
    if (count == 0U) {
        return 0;
    }
    adc_configure_channel(channel, 1U, sample_selector);
    (void)adc_convert_once(); /* discard first conversion */

    uint32_t sum = 0;
    for (uint8_t i = 0; i < count; ++i) {
        sum += adc_convert_once();
    }
    uint32_t average = udiv32(sum, count);
    return (uint16_t)(((average * (uint32_t)g_adc_scale) >> 12) & 0xffffUL);
}

