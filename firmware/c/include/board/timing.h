/* RTC/TIM3/comparator timed probe capture (stock 0x08003640). */
#ifndef OPENLCR_C_TIMING_H
#define OPENLCR_C_TIMING_H

#include <stdint.h>

void configure_timed_probe_capture(uint8_t role);
void timing_inductor_prestart(void);
void timing_capture_stop(void);
void irq16_tim3_handler(void);
void irq31_comparator_handler(void);

#endif /* OPENLCR_C_TIMING_H */
