/* OpenLCR-P1 C startup: vector table, .data/.bss init, reset entry.
 * No assembly startup file is used: the vector table is a C constant array
 * in the .vectors section and reset_handler is a normal C function (the
 * Cortex-M0 loads MSP from vector[0] before entering it).
 */
#include <stdint.h>

#include "board.h"
#include "config.h"
#include "ir.h"
#include "timing.h"

extern int main(void);
extern uint32_t __data_load[];
extern uint32_t __data_start[];
extern uint32_t __data_end[];
extern uint32_t __bss_start[];
extern uint32_t __bss_end[];

static void default_handler(void)
{
    for (;;) {
    }
}

void reset_handler(void);

#define TRAP ((uintptr_t)default_handler)

/* 48 words: 16 system vectors + 32 external IRQ slots (0x08001800..0x080018BF). */
const uintptr_t vector_table[48] __attribute__((section(".vectors"), used)) = {
    [0] = (uintptr_t)LCR_MSP_TOP,
    [1] = (uintptr_t)reset_handler,
    [2] = TRAP, [3] = TRAP, [4] = TRAP, [5] = TRAP, [6] = TRAP, [7] = TRAP,
    [8] = TRAP, [9] = TRAP, [10] = TRAP, [11] = TRAP, [12] = TRAP, [13] = TRAP,
    [14] = TRAP, [15] = TRAP, [16] = TRAP, [17] = TRAP, [18] = TRAP, [19] = TRAP,
    [20] = TRAP, [21] = TRAP, [22] = TRAP, [23] = TRAP,
    [24] = (uintptr_t)irq8_exti_handler, /* IRQ8: EXTI11 */
    [25] = TRAP, [26] = TRAP, [27] = TRAP, [28] = TRAP, [29] = TRAP, [30] = TRAP,
    [31] = TRAP, [32] = (uintptr_t)irq16_tim3_handler, /* IRQ16: TIM3 */
    [33] = (uintptr_t)irq17_tim4_handler, /* IRQ17: TIM4 */
    [34] = TRAP, [35] = TRAP, [36] = (uintptr_t)irq20_tim6_handler, /* IRQ20: TIM6 */
    [37] = TRAP, [38] = TRAP, [39] = TRAP,
    [40] = TRAP, [41] = TRAP, [42] = TRAP, [43] = TRAP,
#if OPENLCR_FEATURE_PC_LINK
    [44] = (uintptr_t)irq28_usart1_handler, /* IRQ28: USART1/USART2 */
#else
    [44] = TRAP,
#endif
    [45] = TRAP,
    [46] = TRAP, [47] = (uintptr_t)irq31_comparator_handler, /* IRQ31: COMP/EXTI18 */
};

_Static_assert(sizeof(vector_table) / sizeof(vector_table[0]) == 48,
               "Cortex-M0 vector table must contain 48 entries");

__attribute__((noreturn)) void reset_handler(void)
{
    board_irq_disable();

    uint32_t *dst = __data_start;
    const uint32_t *src = __data_load;
    while (dst < __data_end) {
        *dst++ = *src++;
    }
    for (dst = __bss_start; dst < __bss_end; ++dst) {
        *dst = 0;
    }

    (void)main();
    for (;;) {
    }
}
