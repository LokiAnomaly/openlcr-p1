/* Transient manual functions: Continuity, Live R, Potentiometer and
 * DHT11/DHT22 sensor test.  They are opened from Tools → Measurements, active
 * only until stopped or until the Tools menu, IR switch or low-power path
 * takes over, and are never stored in settings.  Short MODE/ZENER never enters
 * Zener mode while a manual function
 * is active; DHT and Potentiometer use it to toggle their Info page, while
 * Continuity/Live R ignore it.  All run only while idle in component mode
 * (PC14 low, Zener off). */
#ifndef OPENLCR_C_MANUAL_H
#define OPENLCR_C_MANUAL_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MANUAL_MODE_NONE = 0,
    MANUAL_MODE_CONTINUITY = 1,
    MANUAL_MODE_LIVE_R = 2,
    MANUAL_MODE_POT = 3,
    MANUAL_MODE_DHT = 4
} manual_mode_t;

/* Open a manual function directly; replaces any active function. */
void manual_start(uint8_t mode);

/* True while a manual function is open. */
bool manual_mode_active(void);

/* Called once per main-loop tick when a function is active, idle and in
 * component mode.  Manages periodic measurement, PB3 relay hold, buzzer tone
 * (continuity) and drawing. */
void manual_service(uint32_t now_ticks_5ms);

/* TEST short in manual mode toggles Hold/Resume. */
void manual_toggle_hold(void);

/* Release PB3 (if held by manual mode), stop continuity tone and power the
 * DHT sensor off.  Safe to call repeatedly. */
void manual_stop(void);

/* Force a screen redraw on next service (used when returning from menu). */
void manual_request_redraw(void);
/* Short ZENER press in an active manual mode: DHT/Potentiometer toggle their
 * info page and return true when consumed; Continuity/Live R return false. */
bool manual_handle_mode_short(void);

/* PC-link mode: suppress all LCD updates and the continuity result tone
 * while keeping the existing acquisition state machine running. */
void manual_set_pc_mode(bool on);

/* Idempotent hold control for MANUAL_HOLD.  Returns false when no manual
 * function is active. */
bool manual_pc_set_hold(uint8_t hold);

/* Snapshot for MANUAL_GET.  Unused numeric fields are zero. */
typedef struct {
    uint8_t function;       /* manual_mode_t */
    uint8_t hold;
    uint8_t res_valid;
    uint8_t res_ra;
    uint8_t res_rb;
    uint64_t res_deci;
    uint8_t pot_mapped;
    uint8_t pot_valid;
    uint8_t pot_bad_active;
    uint8_t pot_stable;
    uint8_t pot_track_status;
    uint8_t pot_wiper;
    uint8_t pot_end_a;
    uint8_t pot_end_b;
    uint8_t pot_pos;
    uint8_t pot_min_pos;
    uint8_t pot_max_pos;
    uint8_t pot_mismatch;
    uint8_t pot_faults;
    uint8_t pot_wear_score;
    uint8_t pot_signal_miss;
    uint64_t pot_total;
    uint64_t pot_leg_l;
    uint64_t pot_leg_r;
    uint64_t pot_pair[3];
    uint8_t dht_detecting;
    uint8_t dht_detected;
    uint8_t dht_have_raw;
    uint8_t dht_checksum_ok;
    uint8_t dht_type;
    uint8_t dht_last_status;
    uint8_t dht_vdd;
    uint8_t dht_data;
    uint8_t dht_gnd;
    uint16_t dht_humidity_tenths;
    int16_t dht_temp_tenths;
    uint8_t dht_raw[5];
    uint32_t dht_frames;
    uint32_t dht_errors;
} manual_pc_t;

void manual_get_pc(manual_pc_t *out);

#endif /* OPENLCR_C_MANUAL_H */
