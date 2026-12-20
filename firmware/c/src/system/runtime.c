/* Minimal ARM EABI runtime helpers implemented in C for freestanding builds. */
#include <stdint.h>

#include "math.h"

uint32_t __aeabi_uidiv(uint32_t numerator, uint32_t denominator)
{
    return udiv32(numerator, denominator);
}

/* ARM EABI returns quotient in r0 and remainder in r1. Returning a 64-bit
 * value places the low word in r0 and the high word in r1. */
uint64_t __aeabi_uidivmod(uint32_t numerator, uint32_t denominator)
{
    uint32_t remainder = 0;
    uint32_t quotient = udivmod32(numerator, denominator, &remainder);
    return ((uint64_t)remainder << 32) | (uint64_t)quotient;
}

/* Compiler-generated structure copies call these ARM EABI entry points.
 * Byte-wise loops keep them safe for any alignment. */
void *__aeabi_memcpy(void *dest, const void *src, uint32_t count)
{
    uint8_t *d = (uint8_t *)dest;
    const uint8_t *s = (const uint8_t *)src;
    while (count-- != 0U) {
        *d++ = *s++;
    }
    return dest;
}

void *__aeabi_memcpy4(void *dest, const void *src, uint32_t count)
{
    return __aeabi_memcpy(dest, src, count);
}

void *__aeabi_memclr(void *dest, uint32_t count)
{
    uint8_t *d = (uint8_t *)dest;
    while (count-- != 0U) {
        *d++ = 0U;
    }
    return dest;
}

void *__aeabi_memclr8(void *dest, uint32_t count)
{
    return __aeabi_memclr(dest, count);
}

void *__aeabi_memset(void *dest, uint32_t count, int value)
{
    uint8_t *d = (uint8_t *)dest;
    while (count-- != 0U) {
        *d++ = (uint8_t)value;
    }
    return dest;
}

void *__aeabi_memset8(void *dest, uint32_t count, int value)
{
    return __aeabi_memset(dest, count, value);
}

uint64_t __aeabi_lmul(uint64_t a, uint64_t b)
{
    return lmul64(a, b);
}

uint64_t __aeabi_llsr(uint64_t value, uint32_t shift)
{
    if (shift == 0U) {
        return value;
    }
    if (shift >= 64U) {
        return 0;
    }
    uint32_t lo = (uint32_t)value;
    uint32_t hi = (uint32_t)(value >> 32);
    if (shift >= 32U) {
        return (uint64_t)(hi >> (shift - 32U));
    }
    uint32_t new_lo = (lo >> shift) | (hi << (32U - shift));
    uint32_t new_hi = hi >> shift;
    return ((uint64_t)new_hi << 32) | (uint64_t)new_lo;
}
