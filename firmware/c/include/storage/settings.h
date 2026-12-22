/* Runtime user settings (RAM copy; persisted in the flash persistence record).
 *
 * Only user-changeable preferences live here.  Measurement/calibration
 * constants and feature switches belong in config.h.  Settings are loaded at
 * boot from storage.c and saved together with the calibration payload when
 * the user leaves the Tools menu after changing something.
 */
#ifndef OPENLCR_C_SETTINGS_H
#define OPENLCR_C_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

/* Persisted payload length in bytes (must match settings_serialize). */
#define SETTINGS_PAYLOAD_SIZE 8U

typedef enum {
    SETTINGS_AUTO_OFF_30S = 0,
    SETTINGS_AUTO_OFF_60S = 1,
    SETTINGS_AUTO_OFF_120S = 2,
    SETTINGS_AUTO_OFF_300S = 3,
    SETTINGS_AUTO_OFF_OFF = 4,
    SETTINGS_AUTO_OFF_COUNT = 5
} settings_auto_off_t;

typedef enum {
    SETTINGS_CONT_5OHM = 0,
    SETTINGS_CONT_10OHM = 1,
    SETTINGS_CONT_50OHM = 2,
    SETTINGS_CONT_100OHM = 3,
    SETTINGS_CONT_COUNT = 4
} settings_continuity_t;

/* Serialized payload layout: buzzer_on, auto_off_code, continuity_code,
 * then five reserved zero bytes.  Manual functions are transient and not
 * stored. */
typedef struct {
    uint8_t buzzer_on;         /* 0/1 */
    uint8_t auto_off_code;     /* settings_auto_off_t */
    uint8_t continuity_code;   /* settings_continuity_t */
    uint8_t reserved[5];       /* must be 0 */
} openlcr_settings_t;

/* Reset the RAM settings to the compile-time factory defaults from config.h. */
void settings_reset_defaults(void);

const openlcr_settings_t *settings_const(void);

/* s is required non-null. */
bool settings_validate(const openlcr_settings_t *s);

void settings_toggle_buzzer(void);
void settings_step_auto_off(void);
void settings_step_continuity(void);

/* Derived helper values used by the application loop. */
uint32_t settings_auto_off_ticks(void);   /* 0 = auto-off disabled */
uint16_t settings_continuity_ohms(void);  /* 5, 10, 50 or 100 */
const char *settings_buzzer_text(void);

/* Serialize/deserialize the fixed 8-byte settings payload.  Deserialization
 * validates all fields and leaves the current RAM settings untouched on
 * failure. */
/* out/in are required non-null buffers. */
bool settings_serialize(uint8_t out[SETTINGS_PAYLOAD_SIZE]);
bool settings_deserialize(const uint8_t in[SETTINGS_PAYLOAD_SIZE]);

#endif /* OPENLCR_C_SETTINGS_H */
