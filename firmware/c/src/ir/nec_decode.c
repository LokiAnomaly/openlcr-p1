/* Pure NEC-style decoder matching stock 0x08004848 thresholds/order.
 * Intervals are 1 us ticks captured from 68 edges:
 *   intervals[0] is the start marker; lead is intervals[1] and [2];
 *   each of 32 bits uses burst (mark) + space intervals starting at [3];
 *   interval[67] is the trailing stop burst and is not decoded.
 */
#include "nec_decode.h"

bool nec_decode_frame(const uint16_t intervals[NEC_INTERVAL_COUNT], uint8_t out[4])
{
    uint16_t lead = intervals[1];
    bool lead_ok = (lead >= 4000U && lead <= 5000U);
    if (!lead_ok) {
        if (lead < 8000U) {
            return false;
        }
        uint16_t lead_space = intervals[2];
        if (lead_space < 4000U || lead_space > 5000U) {
            return false;
        }
    }

    uint32_t index = 3U;
    for (uint32_t byte = 0U; byte < 4U; ++byte) {
        uint8_t value = 0U;
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            uint16_t burst = intervals[index++];
            if (burst < 410U || burst > 710U) {
                return false;
            }
            uint16_t space = intervals[index++];
            if (space >= 410U && space <= 710U) {
                /* logical zero */
            } else if (space >= 1530U && space <= 1830U) {
                value |= (uint8_t)(1U << bit);
            } else {
                return false;
            }
        }
        out[byte] = value;
    }
    return true;
}
