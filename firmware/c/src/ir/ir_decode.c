/* Multi-protocol IR decoder: NEC, NEC repeat, Samsung 32,
 * Sony SIRC 12/15/20, RC5 and RC6 mode 0.  Timing tolerances are in us.
 */
#include "ir_decode.h"

#include "nec_decode.h"

static bool in_range(uint16_t value, uint16_t lo, uint16_t hi)
{
    return value >= lo && value <= hi;
}

static void clear_decoded(ir_decoded_t *out)
{
    out->protocol = (uint8_t)IR_PROTO_NONE;
    out->bits = 0U;
    out->repeat = 0U;
    out->toggle = 0U;
    for (uint32_t i = 0U; i < 4U; ++i) {
        out->data[i] = 0U;
    }
    out->address = 0U;
    out->command = 0U;
    out->lead_mark = 0U;
    out->lead_space = 0U;
    out->bit_mark = 0U;
    out->bit_space = 0U;
}

/* Shared 32-bit pulse-distance decoder: mark/space thresholds differ per
 * protocol (NEC tolerant vs Samsung), while the bit/byte assembly is common. */
static bool decode_pd32(const uint16_t *intervals, uint32_t start,
                        uint16_t mark_lo, uint16_t mark_hi,
                        uint16_t zero_lo, uint16_t zero_hi,
                        uint16_t one_lo, uint16_t one_hi,
                        uint8_t bytes[4])
{
    uint32_t idx = start;
    for (uint32_t byte = 0U; byte < 4U; ++byte) {
        uint8_t value = 0U;
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            uint16_t mark = intervals[idx++];
            uint16_t space = intervals[idx++];
            if (!in_range(mark, mark_lo, mark_hi)) {
                return false;
            }
            if (in_range(space, zero_lo, zero_hi)) {
                /* logical zero */
            } else if (in_range(space, one_lo, one_hi)) {
                value |= (uint8_t)(1U << bit);
            } else {
                return false;
            }
        }
        bytes[byte] = value;
    }
    return true;
}

/* Expand pulse-distance intervals into 1T/2T half-bit levels. */
static bool expand_units(const uint16_t *intervals, uint8_t count, uint32_t start,
                         uint8_t *units, uint8_t max_units, uint8_t expected,
                         uint16_t short_lo, uint16_t short_hi,
                         uint16_t long_lo, uint16_t long_hi)
{
    uint8_t n = 0U;
    for (uint32_t i = start; i < count; ++i) {
        uint16_t dur = intervals[i];
        uint8_t u;
        if (in_range(dur, short_lo, short_hi)) {
            u = 1U;
        } else if (in_range(dur, long_lo, long_hi)) {
            u = 2U;
        } else {
            return false;
        }
        uint8_t level = ((i & 1U) != 0U) ? 1U : 0U; /* odd = mark */
        if ((uint16_t)n + u > max_units) {
            return false;
        }
        while (u-- != 0U) {
            units[n++] = level;
        }
    }
    return n == expected;
}

/* Decode Manchester/biphase bit pairs (1,0 => 1; 0,1 => 0). */
static bool decode_biphase(const uint8_t *units, uint8_t nbits, uint32_t *out)
{
    uint32_t value = 0UL;
    for (uint32_t bit = 0U; bit < nbits; ++bit) {
        uint8_t first = units[bit * 2U];
        uint8_t second = units[bit * 2U + 1U];
        if (first == 1U && second == 0U) {
            value = (value << 1) | 1UL;
        } else if (first == 0U && second == 1U) {
            value = value << 1;
        } else {
            return false;
        }
    }
    *out = value;
    return true;
}

static bool decode_nec_repeat(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (count != 4U) {
        return false;
    }
    if (!in_range(intervals[1], 8000U, 10000U)
        || !in_range(intervals[2], 1800U, 2600U)
        || !in_range(intervals[3], 350U, 850U)) {
        return false;
    }
    out->protocol = (uint8_t)IR_PROTO_NEC_REPEAT;
    out->bits = 0U;
    out->repeat = 1U;
    out->lead_mark = intervals[1];
    out->lead_space = intervals[2];
    out->bit_mark = intervals[3];
    return true;
}

static bool decode_nec_full(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (count < NEC_INTERVAL_COUNT) {
        return false;
    }
    uint16_t iv[NEC_INTERVAL_COUNT];
    for (uint32_t i = 0U; i < NEC_INTERVAL_COUNT; ++i) {
        iv[i] = intervals[i];
    }
    uint8_t bytes[4];
    if (!nec_decode_frame(iv, bytes)) {
        return false;
    }
    out->protocol = (uint8_t)IR_PROTO_NEC;
    out->bits = 32U;
    for (uint32_t i = 0U; i < 4U; ++i) {
        out->data[i] = bytes[i];
    }
    out->address = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
    out->command = (uint16_t)(((uint16_t)bytes[2] << 8) | bytes[3]);
    out->lead_mark = iv[1];
    out->lead_space = iv[2];
    out->bit_mark = iv[3];
    out->bit_space = iv[4];
    return true;
}

/* Tolerant NEC 32 decoder for slightly off-spec remotes.  Falls back to the
 * stock threshold decoder for the legacy missed-first-edge lead range. */
static bool decode_nec_tolerant(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (count < 4U) {
        return false;
    }
    uint16_t lead_mark = intervals[1];
    uint16_t lead_space = intervals[2];
    bool standard_lead = in_range(lead_mark, 7500U, 10500U)
                      && in_range(lead_space, 3400U, 5600U);
    if (!standard_lead) {
        return decode_nec_full(intervals, count, out);
    }
    if (count < 67U) {
        return false;
    }
    uint8_t bytes[4] = {0U, 0U, 0U, 0U};
    if (!decode_pd32(intervals, 3U, 320U, 900U, 320U, 950U, 1200U, 2150U, bytes)) {
        return false;
    }
    uint32_t idx = 67U;
    if (idx < count && !in_range(intervals[idx], 150U, 1100U)) {
        return false;
    }
    out->protocol = (uint8_t)IR_PROTO_NEC;
    out->bits = 32U;
    for (uint32_t i = 0U; i < 4U; ++i) {
        out->data[i] = bytes[i];
    }
    out->address = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
    out->command = (uint16_t)(((uint16_t)bytes[2] << 8) | bytes[3]);
    out->lead_mark = lead_mark;
    out->lead_space = lead_space;
    out->bit_mark = intervals[3];
    out->bit_space = intervals[4];
    return true;
}

static bool decode_samsung(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (count < NEC_INTERVAL_COUNT) {
        return false;
    }
    uint16_t lead_mark = intervals[1];
    uint16_t lead_space = intervals[2];
    if (!in_range(lead_mark, 3800U, 5200U) || !in_range(lead_space, 3800U, 5200U)) {
        return false;
    }
    uint8_t bytes[4] = {0U, 0U, 0U, 0U};
    if (!decode_pd32(intervals, 3U, 300U, 850U, 300U, 850U, 1250U, 2100U, bytes)) {
        return false;
    }
    if (!in_range(intervals[67], 200U, 1000U)) {
        return false;
    }
    /* Samsung frames carry address and command with their complements. */
    if (bytes[1] != (uint8_t)~bytes[0] || bytes[3] != (uint8_t)~bytes[2]) {
        return false;
    }
    out->protocol = (uint8_t)IR_PROTO_SAMSUNG;
    out->bits = 32U;
    for (uint32_t i = 0U; i < 4U; ++i) {
        out->data[i] = bytes[i];
    }
    out->address = bytes[0];
    out->command = bytes[2];
    out->lead_mark = lead_mark;
    out->lead_space = lead_space;
    out->bit_mark = intervals[3];
    out->bit_space = intervals[4];
    return true;
}

static bool decode_sony(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (count < 8U) {
        return false;
    }
    if (!in_range(intervals[1], 1700U, 3200U) || !in_range(intervals[2], 250U, 1100U)) {
        return false;
    }
    uint32_t stream = 0UL;
    uint8_t bits = 0U;
    uint32_t pos = 3U;
    while (pos + 1U < count) {
        uint16_t mark = intervals[pos];
        uint16_t space = intervals[pos + 1U];
        if (!in_range(mark, 250U, 950U)) {
            return false;
        }
        if (bits >= 20U) {
            return false;
        }
        if (in_range(space, 250U, 950U)) {
            /* zero */
        } else if (in_range(space, 950U, 1700U)) {
            stream |= (1UL << bits);
        } else {
            return false;
        }
        ++bits;
        pos += 2U;
    }
    if (pos < count) {
        /* Tolerate a trailing final mark after the last bit. */
        if (!in_range(intervals[pos], 250U, 950U)) {
            return false;
        }
        ++pos;
    }
    if (pos != count || (bits != 12U && bits != 15U && bits != 20U)) {
        return false;
    }
    out->protocol = (bits == 12U) ? (uint8_t)IR_PROTO_SONY12
                  : (bits == 15U) ? (uint8_t)IR_PROTO_SONY15
                                  : (uint8_t)IR_PROTO_SONY20;
    out->bits = bits;
    for (uint32_t i = 0U; i < 4U; ++i) {
        out->data[i] = (uint8_t)((stream >> (i * 8UL)) & 0xffUL);
    }
    out->command = (uint16_t)(stream & 0x7fUL);
    out->address = (uint16_t)(stream >> 7);
    out->lead_mark = intervals[1];
    out->lead_space = intervals[2];
    out->bit_mark = intervals[3];
    out->bit_space = intervals[4];
    return true;
}

/* RC6 mode 0: 6T mark + 2T space leader, then 21 bi-phase bits (start=1,
 * mode=000, trailer=1, 16 data bits MSB-first) with T ~= 444 us.  Each
 * half-bit is one T; consecutive same-level halves merge into 2T intervals. */
static bool decode_rc6(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (count < 6U) {
        return false;
    }
    if (!in_range(intervals[1], 2100U, 3300U)
        || !in_range(intervals[2], 500U, 1400U)) {
        return false;
    }
    uint8_t units[42];
    if (!expand_units(intervals, count, 3U, units, 42U, 42U,
                      250U, 650U, 650U, 1250U)) {
        return false;
    }
    uint32_t value = 0UL;
    if (!decode_biphase(units, 21U, &value)) {
        return false;
    }
    if (((value >> 20) & 1UL) != 1UL
        || ((value >> 17) & 7UL) != 0UL
        || ((value >> 16) & 1UL) != 1UL) {
        return false;
    }
    uint16_t data = (uint16_t)(value & 0xffffUL);
    out->protocol = (uint8_t)IR_PROTO_RC6;
    out->bits = 21U;
    out->address = (uint16_t)((data >> 8) & 0xffU);
    out->command = (uint16_t)(data & 0xffU);
    out->data[0] = (uint8_t)((value >> 16) & 0xffUL);
    out->data[1] = (uint8_t)((value >> 8) & 0xffUL);
    out->data[2] = (uint8_t)(value & 0xffUL);
    out->data[3] = 0U;
    out->lead_mark = intervals[1];
    out->lead_space = intervals[2];
    out->bit_mark = intervals[3];
    out->bit_space = intervals[4];
    return true;
}

static bool decode_rc5(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (count < 6U) {
        return false;
    }
    uint8_t units[28];
    if (!expand_units(intervals, count, 1U, units, 28U, 28U,
                      550U, 1300U, 1350U, 2350U)) {
        return false;
    }
    uint32_t value = 0UL;
    if (!decode_biphase(units, 14U, &value)) {
        return false;
    }
    /* Two start bits are always 1 in RC5. */
    if (((value >> 12) & 0x3UL) != 0x3UL) {
        return false;
    }
    out->protocol = (uint8_t)IR_PROTO_RC5;
    out->bits = 14U;
    out->toggle = (uint8_t)((value >> 11) & 1UL);
    out->address = (uint16_t)((value >> 6) & 0x1fUL);
    out->command = (uint16_t)(value & 0x3fUL);
    out->data[0] = (uint8_t)(value >> 8);
    out->data[1] = (uint8_t)value;
    out->lead_mark = intervals[1];
    out->lead_space = intervals[2];
    out->bit_mark = intervals[1];
    out->bit_space = intervals[2];
    return true;
}

bool ir_decode_frame(const uint16_t *intervals, uint8_t count, ir_decoded_t *out)
{
    if (intervals == 0 || out == 0 || count < 4U) {
        return false;
    }
    clear_decoded(out);
    if (decode_nec_repeat(intervals, count, out)) {
        return true;
    }
    /* Samsung shares the 32-bit pulse-distance structure with NEC but uses a
     * 4.5/4.5 ms lead.  Resolve that lead shape as Samsung first so NEC's
     * legacy "missed first edge" lead range cannot swallow Samsung frames. */
    if (count >= NEC_INTERVAL_COUNT && in_range(intervals[1], 3800U, 5200U)
        && in_range(intervals[2], 3800U, 5200U)) {
        if (decode_samsung(intervals, count, out)) {
            return true;
        }
        clear_decoded(out);
        return false;
    }
    if (decode_nec_tolerant(intervals, count, out)) {
        return true;
    }
    /* RC6's 6T/2T leader overlaps Sony's 4T/1T tolerance range, so try the
     * stricter 42-half-bit RC6 decoder first; it rejects ordinary Sony frames. */
    if (decode_rc6(intervals, count, out)) {
        return true;
    }
    if (decode_sony(intervals, count, out)) {
        return true;
    }
    if (decode_rc5(intervals, count, out)) {
        return true;
    }
    clear_decoded(out);
    return false;
}
