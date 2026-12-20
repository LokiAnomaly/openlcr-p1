/* Persistent calibration record access and stock calibration primitives.
 * The protected stock record page at 0x0800FE00-0x08010000 is never written.
 */
#ifndef OPENLCR_C_CALIBRATION_H
#define OPENLCR_C_CALIBRATION_H

#include <stdbool.h>
#include <stdint.h>

#define CAL_RECORD_ADDR 0x0800FFD0UL
#define CAL_MAGIC        0x4B6E4564UL
/* Safe persistence page for the stock-layout record when the protected page
 * has no valid record (stock updater erases 0x0800FFD0 on every update).
 * Lives before the protected calibration page and is overwritten on the next
 * firmware update, so the first boot after flashing runs calibration once. */
#define CAL_SAFE_PAGE_ADDR   0x0800FC00UL
#define CAL_SAFE_RECORD_ADDR 0x0800FC00UL

extern uint8_t g_cal_payload[16];
extern bool g_cal_valid;

bool calibration_load_read_only(void);
uint8_t calibration_short_state(void);
/* Fill the working payload with stock uncalibrated defaults (scale 4940,
 * zero timing offsets) and restore the live ADC scale to that default. */
void calibration_apply_defaults(void);
/* Compute one plausible ADC-scale reference and apply it; returns false for
 * out-of-range readings without changing live state. */
bool calibration_calibrate_adc_scale(uint8_t sample_count);
uint8_t calibration_calibrate_timed_probe_path(uint8_t role_a, uint8_t role_b);
/* Complete open-probe calibration: ADC scale + all three timed probe paths.
 * Restores defaults and returns false if any step produces an implausible
 * value.  Caller must verify all probes are open first. */
bool calibration_run_open_calibration(uint8_t sample_count);
bool calibration_save_safe_record(void);

#endif /* OPENLCR_C_CALIBRATION_H */
