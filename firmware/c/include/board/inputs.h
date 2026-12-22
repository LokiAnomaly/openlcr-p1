/* Board user inputs: TEST (PC13), MODE (PF7), transistor/IR switch (PC14).
 * Stock-style 5 ms debounce and event queue (0x08004124 / 0x080052B8). */
#ifndef OPENLCR_C_INPUTS_H
#define OPENLCR_C_INPUTS_H

#include "regs.h"

/* Event codes emitted by the stock button FSM: 10*(mask+2)+code. */
#define INPUT_EVENT_TEST_SHORT  33U
#define INPUT_EVENT_TEST_LONG   37U
#define INPUT_EVENT_TEST_REL    38U
#define INPUT_EVENT_MODE_SHORT  43U
#define INPUT_EVENT_MODE_LONG   47U
#define INPUT_EVENT_MODE_REL    48U

void inputs_init(void);
uint8_t lcr_buttons_read_raw(void);
bool input_test_pressed(void);
bool input_mode_pressed(void);
bool input_ir_switch_high(void);

/* Called once per 5 ms main-loop tick; debounces raw samples for 4 ticks and
 * runs the per-button hold/release FSM.  Paused while a measurement is busy. */
void inputs_tick_5ms(void);
void inputs_set_busy(bool busy);
void inputs_set_pc_mode(bool on);
uint8_t input_pop_event(void);
void input_clear_events(void);

#endif /* OPENLCR_C_INPUTS_H */
