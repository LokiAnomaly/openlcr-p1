/* N32G032 ADC1 read-only acquisition helpers. */
#ifndef OPENLCR_C_ADC_H
#define OPENLCR_C_ADC_H

#include "regs.h"

void adc_set_scale(uint16_t scale);
uint16_t adc_get_scale(void);

void adc_init_safe(void);
void adc_configure_channel(uint8_t channel, uint8_t rank, uint8_t sample_selector);
uint16_t adc_convert_once(void);

/* Stock raw inline conversion sequence used by acquire_esr/acquire_voltage_loss:
 * start one conversion (SWSTART), wait for ENDC, clear ENDC, optionally read
 * the full ADC_DAT word.  The read returns the complete register word like
 * stock's raw `ldr [ADC+0x50]`; callers narrow to 16 bits where the stock code
 * stores a halfword. */
void adc_start_conversion(void);
void adc_wait_endc_clear(void);
void adc_start_wait_clear(void);
uint32_t adc_read_data_word(void);

/* Stock-compatible scaled average: (average * scale) >> 12. */
uint16_t adc_average_scaled(uint8_t channel, uint8_t sample_selector, uint8_t count);

#endif /* OPENLCR_C_ADC_H */
