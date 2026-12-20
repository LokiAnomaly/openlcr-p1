/* PA11 EXTI11 / TIM4 IR capture, multi-protocol decode stats and events. */
#ifndef OPENLCR_C_IR_H
#define OPENLCR_C_IR_H

#include "ir_decode.h"
#include "regs.h"

typedef struct {
    uint8_t have;       /* at least one complete capture was decoded/attempted */
    uint8_t valid;      /* last complete capture decoded successfully */
    uint8_t protocol;   /* ir_protocol_t */
    uint8_t bits;       /* payload bit count */
    uint8_t repeat;     /* NEC repeat frame */
    uint8_t pulses;     /* captured interval count */
    uint16_t lead_mark;
    uint16_t lead_space;
    uint16_t bit_mark;
    uint16_t bit_space;
    uint16_t address;
    uint16_t command;
    uint32_t frames;    /* successful decoded frames since reset */
    uint32_t errors;    /* rejected complete captures since reset */
} ir_info_t;

typedef enum {
    IR_POLL_ACTIVE = 0,
    IR_POLL_REARM = 1,
    IR_POLL_OK = 2,
    IR_POLL_BAD = 3,
} ir_poll_result_t;

void ir_init_hw(void);
void ir_disable(void);
void ir_arm(void);
ir_poll_result_t ir_poll(ir_decoded_t *out);
#define IR_HISTORY_DEPTH 5U
typedef struct {
    uint8_t protocol; /* ir_protocol_t */
    uint8_t bits;
    uint16_t address;
    uint16_t command;
} ir_history_entry_t;

typedef struct {
    uint8_t count; /* newest first, 0..IR_HISTORY_DEPTH */
    ir_history_entry_t entries[IR_HISTORY_DEPTH];
} ir_history_t;

void ir_get_info(ir_info_t *out);
void ir_get_history(ir_history_t *out);
void ir_reset_info(void);

/* Vector table entries (IRQ8 = EXTI11, IRQ17 = TIM4). */
void irq8_exti_handler(void);
void irq17_tim4_handler(void);

#endif /* OPENLCR_C_IR_H */
