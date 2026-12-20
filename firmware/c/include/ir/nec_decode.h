/* Pure NEC-style 32-bit frame decoder shared by firmware and host tests. */
#ifndef OPENLCR_C_NEC_DECODE_H
#define OPENLCR_C_NEC_DECODE_H

#include <stdbool.h>
#include <stdint.h>

#define NEC_INTERVAL_COUNT 68U

/* Decode intervals[0..67] (1 us ticks). On success writes bytes
 * out[0..3] in stream order (LSB-first per byte) and returns true. */
bool nec_decode_frame(const uint16_t intervals[NEC_INTERVAL_COUNT], uint8_t out[4]);

#endif /* OPENLCR_C_NEC_DECODE_H */
