/* RTC/TIM3/comparator timed probe capture.
 * Register sequence follows stock configure_timed_probe_capture (0x08003640)
 * and its small RTC/TIM3 helpers. Used by capacitance timing and inductance.
 */
#include "timing.h"
#include "board.h"
#include "measure.h"
#include "probe.h"
#include "regs.h"

#define TIMING_EXTI_MASK (1UL << 18)

static void timing_rtc_status_clear(uint32_t mask)
{
    for (volatile uint32_t i = 0; i < 15UL; ++i) {
    }
    RTC_SR &= ~mask;
}

static void timing_rtc_cr_set_bit0(void)
{
    RTC_CR |= 1UL;
}

static void timing_rtc_cr_clear_bit0(void)
{
    RTC_CR &= ~1UL;
}

static void timing_rtc_cfg(uint8_t selector)
{
    /* Stock 0x08002c64 + 0x08002bc8(0): configure RTC block 0
     * (+0x10/+0x14/+0x18).  CFG_A clears bits 0..16 as well as 19..20 and
     * writes selector in bits 4..5 plus 0x0e; bits 17..18 and >=21 survive. */
    uint32_t v = RTC_CFG_A;
    v &= ~((3UL << 19) | 0x0001ffffUL);
    v |= ((uint32_t)selector) | 0x0eUL;
    RTC_CFG_A = v;

    uint32_t mid = RTC_CFG_B;
    mid &= ~0x7ffUL;
    mid |= 2UL;
    RTC_CFG_B = mid;
    RTC_CFG_C = 0xffffUL;
}

static void timing_rtc_cmp_cfg(void)
{
    /* Stock 0x08002b38(0, 32, 1): CMP_CTRL clears bits 1..6, then sets
     * bit5 and bit0. */
    uint32_t v = RTC_CMP_CTRL;
    v &= ~0x7eUL;
    v |= 0x20UL;
    v |= 0x01UL;
    RTC_CMP_CTRL = v;
}

/* Stock inductor pre-start sequence (0x08004b2a/0x08004b32/0x08004b3e):
 * clear pending RTC status, then clear the TIM3 update flag before the
 * capture starts.  This runs after the second probe-release drive and
 * before RTC/TIM3 are started. */
void timing_inductor_prestart(void)
{
    timing_rtc_status_clear(1UL);
    TIM3_SR &= ~1UL;
}

/* Stop the timed capture cleanly after a result, timeout or abort. */
void timing_capture_stop(void)
{
    RTC_CFG_A &= ~1UL;
    TIM3_CR1 &= ~1UL;
    TIM3_DIER &= ~1UL;
}

static void timing_nvic_enable(uint8_t irq, uint8_t priority)
{
    uint32_t word = (uint32_t)irq / 4UL;
    uint32_t byte = (uint32_t)irq % 4UL;
    uint32_t addr = NVIC_IPR_BASE + word * 4UL;
    uint32_t value = REG32(addr);
    value &= ~(0xffUL << (byte * 8UL));
    value |= ((uint32_t)priority << 6) << (byte * 8UL);
    REG32(addr) = value;
    REG32(NVIC_ISER_BASE) = 1UL << ((uint32_t)irq & 31UL);
}

void configure_timed_probe_capture(uint8_t role)
{
    static const uint8_t selector[3] = {0U, 16U, 32U};

    uint8_t r6 = (role < 3U) ? selector[role] : 0U;

    RCC_APB1ENR |= 0x302UL;
    RCC_APB2ENR |= 0x5UL;

    probe_configure((role < 3U) ? kProbeSense[role] : 0U);

    EXTI_PR = TIMING_EXTI_MASK; /* 0x08003cb0 */
    EXTI_IMR &= ~TIMING_EXTI_MASK;
    EXTI_EMR &= ~TIMING_EXTI_MASK;
    EXTI_IMR |= TIMING_EXTI_MASK;
    EXTI_RTSR &= ~TIMING_EXTI_MASK;
    EXTI_FTSR &= ~TIMING_EXTI_MASK;
    EXTI_RTSR |= TIMING_EXTI_MASK;

    timing_rtc_status_clear(1UL); /* sub_08002b04(1) */

    timing_nvic_enable(31U, 1U);
    timing_nvic_enable(16U, 0U);

    timing_rtc_cfg(r6);
    timing_rtc_cmp_cfg();

    /* Stock sub_08008434 + sub_08008308: TIM3 counts at 48 MHz, ARR=0xffff
     * (one update interrupt every ~1.365 ms for the 9521-tick timeout). */
    TIM3_CR1 = 0;
    TIM3_PSC = 0;
    TIM3_ARR = 0xffffUL;
    TIM3_EGR = 1UL;
    TIM3_PSC = 0;
    TIM3_EGR = 1UL;
    TIM3_SR &= ~1UL; /* sub_080082bc */

    timing_rtc_status_clear(1UL);
    EXTI_PR = TIMING_EXTI_MASK;
    timing_rtc_cr_set_bit0();
    TIM3_DIER |= 1UL;
    /* Stock leaves TIM3 stopped here; capture code starts it explicitly. */
    TIM3_CR1 &= ~1UL;
}

void irq16_tim3_handler(void)
{
    if ((TIM3_SR & 1UL) == 0UL) {
        return;
    }
    if ((TIM3_DIER & 1UL) == 0UL) {
        return;
    }
    TIM3_SR &= ~1UL;

    if ((g_measure.timing_flags & 2U) != 0U) {
        g_measure.timing_timeout++;
    }
    if ((g_measure.ind_flags & 1U) != 0U) {
        g_measure.ind_timeout++;
    }
}

void irq31_comparator_handler(void)
{
    bool exti_pending = ((EXTI_IMR & TIMING_EXTI_MASK) != 0UL)
                        && ((EXTI_PR & TIMING_EXTI_MASK) != 0UL);
    bool rtc_pending = (RTC_SR & 1UL) != 0UL;
    if (!exti_pending && !rtc_pending) {
        return;
    }

    if ((g_measure.ind_flags & 1U) != 0U) {
        if ((TIM3_SR & 1UL) != 0UL && (TIM3_DIER & 1UL) != 0UL) {
            g_measure.ind_timeout++;
        }
        g_measure.ind_capture = (uint16_t)(TIM3_CNT & 0xffffUL);
        g_measure.ind_flags &= (uint8_t)~2U;
    }

    if ((g_measure.timing_flags & 2U) != 0U) {
        if ((TIM3_SR & 1UL) != 0UL && (TIM3_DIER & 1UL) != 0UL) {
            g_measure.timing_timeout++;
        }
        g_measure.timing_capture =
            (g_measure.timing_capture & 0xffff0000UL) | (uint32_t)(TIM3_CNT & 0xffffUL);
        g_measure.timing_flags &= (uint8_t)~1U;
    }

    timing_rtc_status_clear(1UL);
    EXTI_PR = TIMING_EXTI_MASK;
    timing_rtc_cr_clear_bit0();
    TIM3_DIER &= ~1UL;
}
