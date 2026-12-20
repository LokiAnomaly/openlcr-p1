/* Continuous/manual test modes: Continuity, Live R, Potentiometer and
 * experimental DHT11/DHT22 sensor test.  All are driven from the main loop
 * only while the tester is idle in component mode (PC14 low, Zener off). */
#ifndef OPENLCR_C_MANUAL_H
#define OPENLCR_C_MANUAL_H

#include <stdbool.h>
#include <stdint.h>

/* True when the persisted Test mode is anything other than Auto. */
bool manual_mode_selected(void);

/* Called once per main-loop tick when idle and in component mode.  Manages
 * periodic measurement, PB3 relay hold, buzzer tone (continuity) and drawing. */
void manual_service(uint32_t now_ticks_5ms);

/* TEST short in manual mode toggles Hold/Resume. */
void manual_toggle_hold(void);

/* Release PB3 (if held by manual mode), stop continuity tone and power the
 * DHT sensor off.  Safe to call repeatedly. */
void manual_stop(void);

/* Force a screen redraw on next service (used when returning from menu). */
void manual_request_redraw(void);
/* Short ZENER press in a manual mode with secondary info pages (DHT/Pot):
 * toggle the info page and return true when consumed. */
bool manual_handle_mode_short(void);

#endif /* OPENLCR_C_MANUAL_H */
