/* Pure multi-protocol IR frame decoder shared by firmware and host tests.
 *
 * Interval convention (1 us TIM4 ticks):
 *   intervals[0] = first edge timestamp marker (unused);
 *   odd indices 1,3,5,...  = mark (receiver active) durations;
 *   even indices 2,4,6,... = space (receiver idle) durations;
 *   intervals[1] = lead mark, intervals[2] = lead space, ...
 * A frame is decoded once the capture times out after the final edge or the
 * ISR buffer fills.
 */
#ifndef OPENLCR_C_IR_DECODE_H
#define OPENLCR_C_IR_DECODE_H

#include <stdbool.h>
#include <stdint.h>

#define IR_MAX_INTERVALS 160U

typedef enum {
    IR_PROTO_NONE = 0,
    IR_PROTO_NEC = 1,
    IR_PROTO_NEC_REPEAT = 2,
    IR_PROTO_SAMSUNG = 3,
    IR_PROTO_SONY12 = 4,
    IR_PROTO_SONY15 = 5,
    IR_PROTO_SONY20 = 6,
    IR_PROTO_RC5 = 7,
    IR_PROTO_RC6 = 8
} ir_protocol_t;

typedef struct {
    uint8_t protocol;   /* ir_protocol_t */
    uint8_t bits;       /* payload bit count */
    uint8_t repeat;     /* NEC repeat frame */
    uint8_t toggle;     /* RC5 toggle bit */
    uint8_t data[4];    /* protocol payload bytes (for waveform drawing) */
    uint16_t address;
    uint16_t command;
    uint16_t lead_mark;
    uint16_t lead_space;
    uint16_t bit_mark;
    uint16_t bit_space;
} ir_decoded_t;

/* Decode intervals[0..count-1].  On success fills out and returns true. */
bool ir_decode_frame(const uint16_t *intervals, uint8_t count, ir_decoded_t *out);

#endif /* OPENLCR_C_IR_DECODE_H */
