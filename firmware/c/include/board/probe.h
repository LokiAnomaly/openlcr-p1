/* Probe role tables, probe GPIO control and generalized probe ADC sampling.
 * Clean C port of stock helpers:
 *   0x08004174 configure_probe_roles
 *   0x080066B0 configure_probe_gpio
 *   0x08006890 drive_probe_gpio
 *   0x0800482E drive_probe_and_settle
 *   0x08006604 sample_probe_adc
 *   0x08002D4C discharge_and_check_probes
 */
#ifndef OPENLCR_C_PROBE_H
#define OPENLCR_C_PROBE_H

#include "regs.h"

/* Probe selector table indices: word index = stock byte offset / 2. */
enum {
    PR_DRIVE_A_R2 = 0, /* probe[+0]  */
    PR_DRIVE_A_R1 = 1, /* probe[+2]  */
    PR_DRIVE_A_R0 = 2, /* probe[+4]  */
    PR_DRIVE_B_R2 = 3, /* probe[+6]  */
    PR_DRIVE_B_R1 = 4, /* probe[+8]  */
    PR_DRIVE_B_R0 = 5, /* probe[+10] */
    PR_SENSE_R2   = 6, /* probe[+12] */
    PR_SENSE_R1   = 7, /* probe[+14] */
    PR_SENSE_R0   = 8, /* probe[+16] */
};

typedef struct {
    uint8_t role_r2; /* stock 0x2000003A + 7 */
    uint8_t role_r1; /* stock 0x2000003A + 8 */
    uint8_t role_r0; /* stock 0x2000003A + 9 */
    uint16_t pins[9];
} probe_roles_t;

extern probe_roles_t g_probe_roles;

/* Shared selector codes for the three socket roles (role 0/1/2). */
extern const uint16_t kProbeDriveA[3];
extern const uint16_t kProbeDriveB[3];
extern const uint16_t kProbeSense[3];

/* Access a selector by its stock u16 byte offset (0,2,4,...,16). */
#define PROBE_PIN(byte_offset) (g_probe_roles.pins[(byte_offset) / 2U])

void configure_probe_roles(uint8_t r0, uint8_t r1, uint8_t r2);
void probe_configure(uint16_t code);
void probe_configure_input(uint16_t code);
void probe_configure_input_pullup(uint16_t code);
void probe_configure_input_float(uint16_t code);
void probe_drive(uint16_t code, bool high);
void drive_probe_and_settle(uint16_t code, uint32_t delay_ms);
uint16_t sample_probe_adc(uint16_t code, uint8_t delay_selector);
/* Release/discharge probes to a safe analog state.  The fast variant stops
 * once the sense nodes are already low (used by scan/timing/abort).  The full
 * variant also runs the stock 500-sample external-voltage detection window
 * (used by calibration).  When cancelable is true, TEST aborts and leaves
 * probes analog. */
void discharge_probes(bool cancelable);
void discharge_and_check_probes(bool cancelable);
/* Explicit Extras -> Battery measurement.  Caller must keep probes released
 * while the battery is connected; on TEST this runs a short bounded sampling
 * pass (no 500-sample sink window), fills battery_source/value/polarity and
 * returns true when an external source is detected.  Always leaves probes
 * analog/high-Z. */
bool measure_external_battery(bool cancelable);

#endif /* OPENLCR_C_PROBE_H */
