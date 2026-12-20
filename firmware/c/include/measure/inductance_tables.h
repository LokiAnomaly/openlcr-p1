/* Stock piecewise-linear inductance capture tables (0x20000060/0x200001C8 and
 * 0x20000330/0x200004F0 in stock RAM).  Breakpoints are integer ADC/TIM3
 * counts; response values are stored as Q8 fixed point (round(value*256)).
 */
#ifndef OPENLCR_C_INDUCTANCE_TABLES_H
#define OPENLCR_C_INDUCTANCE_TABLES_H

#include <stdint.h>

#define IND_CURVE_LOW_COUNT  45U
#define IND_CURVE_HIGH_COUNT 56U

extern const uint16_t g_ind_curve_low_bp[IND_CURVE_LOW_COUNT];
extern const int32_t g_ind_curve_low_q8[IND_CURVE_LOW_COUNT];
extern const uint16_t g_ind_curve_high_bp[IND_CURVE_HIGH_COUNT];
extern const int32_t g_ind_curve_high_q8[IND_CURVE_HIGH_COUNT];

#endif
