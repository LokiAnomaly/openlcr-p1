/* Pure integer math helpers for the C firmware (no libgcc/libc calls). */
#ifndef OPENLCR_C_MATH_H
#define OPENLCR_C_MATH_H

#include <stdint.h>

uint32_t udivmod32(uint32_t dividend, uint32_t divisor, uint32_t *remainder);
uint32_t udiv32(uint32_t dividend, uint32_t divisor);
uint32_t urem32(uint32_t dividend, uint32_t divisor);
int32_t sdiv32(int32_t dividend, int32_t divisor);
uint32_t isqrt32(uint32_t value);
uint32_t udiv64_32(uint64_t numerator, uint32_t denominator);
uint64_t lmul64(uint64_t a, uint64_t b);

/* Fixed-point helpers used where stock renderers use f32/f64. */
uint32_t f32_round_scale(uint32_t value, uint32_t numerator, uint32_t denominator);

/* Saturating subtraction / absolute difference used by measurement paths. */
static inline uint16_t math_sat_sub16(uint16_t a, uint16_t b)
{
    return (a > b) ? (uint16_t)(a - b) : 0U;
}

static inline uint16_t math_abs_diff16(uint16_t a, uint16_t b)
{
    return (a > b) ? (uint16_t)(a - b) : (uint16_t)(b - a);
}

#endif /* OPENLCR_C_MATH_H */
