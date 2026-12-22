/* PA11 EXTI11 / TIM4 IR capture state and ISRs.
 *
 * Captures up to IR_MAX_INTERVALS edge intervals (1 us TIM4 ticks); TIM4
 * timeout (15 ms without an edge) ends a frame.  ir_poll() decodes NEC,
 * NEC repeat, Samsung, Sony SIRC, RC5 and RC6 through ir_decode.c and keeps
 * a short newest-first history of decoded non-repeat frames.  An identical
 * non-repeat frame repeating within a short window is treated as one button
 * press (duplicate suppression), so it is not counted, beeped or pushed into
 * history twice.
 */
#include "ir.h"
#include "board.h"
#include "ir_decode.h"

_Static_assert(sizeof(ir_history_entry_t) == 5U
               && __builtin_offsetof(ir_history_entry_t, protocol) == 0U
               && __builtin_offsetof(ir_history_entry_t, address) == 1U
               && __builtin_offsetof(ir_history_entry_t, command) == 3U,
               "IR history entry must match protocol/address/command wire layout");

/* Remotes often transmit the same full frame twice per press; NEC start-to-
 * start repeat period is about 108 ms, so use 30 * 5 ms = 150 ms.  Updating
 * the saved timestamp on duplicates also suppresses held-key full frames. */
#define IR_DUPLICATE_WINDOW_TICKS 30U

typedef struct {
    uint8_t valid;
    uint8_t protocol;
    uint8_t bits;
    uint8_t repeat;
    uint8_t toggle;
    uint8_t data[4];
    uint16_t address;
    uint16_t command;
    uint32_t tick;
} ir_last_frame_t;

typedef struct {
    volatile uint8_t flags; /* bit0: capture active */
    volatile uint8_t count;
    volatile uint16_t intervals[IR_MAX_INTERVALS];
} ir_capture_t;

static ir_capture_t g_ir;
static ir_info_t g_info;
static ir_history_t g_history;
static ir_last_frame_t g_last_frame;
static ir_decoded_t g_last_decoded;
static uint8_t g_last_decoded_valid;

static bool same_frame(const ir_decoded_t *decoded)
{
    return g_last_frame.valid != 0U
        && decoded->protocol == g_last_frame.protocol
        && decoded->bits == g_last_frame.bits
        && decoded->toggle == g_last_frame.toggle
        && decoded->address == g_last_frame.address
        && decoded->command == g_last_frame.command
        && decoded->data[0] == g_last_frame.data[0]
        && decoded->data[1] == g_last_frame.data[1]
        && decoded->data[2] == g_last_frame.data[2]
        && decoded->data[3] == g_last_frame.data[3];
}

static void remember_frame(const ir_decoded_t *decoded, uint32_t tick)
{
    g_last_frame.valid = 1U;
    g_last_frame.protocol = decoded->protocol;
    g_last_frame.bits = decoded->bits;
    g_last_frame.repeat = decoded->repeat;
    g_last_frame.toggle = decoded->toggle;
    g_last_frame.address = decoded->address;
    g_last_frame.command = decoded->command;
    for (uint32_t i = 0U; i < 4U; ++i) {
        g_last_frame.data[i] = decoded->data[i];
    }
    g_last_frame.tick = tick;
}

void ir_init_hw(void)
{
    RCC_APB1ENR |= RCC_APB1_TIM4;

    /* PA11 input with pull-up; EXTI11 line selects port A. */
    GPIOA_MODER &= ~LCR_PA11_FIELDS;
    GPIOA_PUPDR = (GPIOA_PUPDR & ~LCR_PA11_FIELDS) | LCR_PA11_PULLUP;
    AFIO_EXTICR3 &= ~0x0000f000UL;

    EXTI_IMR &= ~EXTI_IRQ_MASK;
    EXTI_EMR &= ~EXTI_IRQ_MASK;
    EXTI_RTSR |= EXTI_IRQ_MASK;
    EXTI_FTSR |= EXTI_IRQ_MASK;
    EXTI_PR = EXTI_IRQ_MASK;

    /* TIM4 1 MHz tick at 48 MHz core clock, 15 ms gap timeout. */
    TIM4_CR1 = 0;
    TIM4_PSC = TIM4_PSC_1MHZ;
    TIM4_ARR = TIM4_ARR_15MS;
    TIM4_EGR = 1UL;
    TIM4_CNT = 0;
    uint32_t sr = TIM4_SR;
    TIM4_SR = sr & ~1UL;
    TIM4_DIER = 1UL;

    /* NVIC IRQ8 priority 2, IRQ17 priority 3 (upper two priority bits). */
    REG32(NVIC_IPR_BASE + 8UL) =
        (REG32(NVIC_IPR_BASE + 8UL) & ~0x000000ffUL) | 0x00000080UL;
    REG32(NVIC_IPR_BASE + 16UL) =
        (REG32(NVIC_IPR_BASE + 16UL) & ~0x0000ff00UL) | 0x0000c000UL;
    REG32(NVIC_ICPR_BASE) = NVIC_IRQ8_17_MASK;
    REG32(NVIC_ISER_BASE) = NVIC_IRQ8_17_MASK;

    g_ir.flags = 0;
    g_ir.count = 0;
    ir_reset_info();
}

void ir_reset_info(void)
{
    g_info.have = 0U;
    g_info.protocol = 0U;
    g_info.bits = 0U;
    g_info.lead_mark = 0U;
    g_info.lead_space = 0U;
    g_info.bit_mark = 0U;
    g_info.bit_space = 0U;
    g_info.frames = 0UL;
    g_info.errors = 0UL;
    g_last_frame.valid = 0U;
    g_last_decoded_valid = 0U;
    g_history.count = 0U;
    for (uint32_t i = 0U; i < IR_HISTORY_DEPTH; ++i) {
        g_history.entries[i].protocol = 0U;
        g_history.entries[i].address = 0U;
        g_history.entries[i].command = 0U;
    }
}

void ir_get_info(ir_info_t *out)
{
    if (out != 0) {
        *out = g_info;
    }
}

void ir_get_history(ir_history_t *out)
{
    if (out != 0) {
        *out = g_history;
    }
}

bool ir_capture_active(void)
{
    return (g_ir.flags & 1U) != 0U;
}

bool ir_get_last(ir_decoded_t *out)
{
    if (g_last_decoded_valid == 0U) {
        return false;
    }
    if (out != 0) {
        *out = g_last_decoded;
    }
    return true;
}

void ir_disable(void)
{
    g_ir.flags = 0;
    g_ir.count = 0;
    g_last_frame.valid = 0U;
    g_last_decoded_valid = 0U;

    TIM4_CR1 &= ~1UL;
    uint32_t sr = TIM4_SR;
    TIM4_SR = sr & ~1UL;

    EXTI_IMR &= ~EXTI_IRQ_MASK;
    EXTI_PR = EXTI_IRQ_MASK;
    REG32(NVIC_ICPR_BASE) = NVIC_IRQ8_17_MASK;
}

void ir_arm(void)
{
    /* Quiesce before setting capture-active bit; no EGR here because its
     * update flag would trigger IRQ17 and immediately disarm capture. */
    g_ir.flags = 0;
    g_ir.count = 0;

    TIM4_CR1 &= ~1UL;
    TIM4_CNT = 0;
    uint32_t sr = TIM4_SR;
    TIM4_SR = sr & ~1UL;

    EXTI_PR = EXTI_IRQ_MASK;
    EXTI_IMR |= EXTI_IRQ_MASK;
    REG32(NVIC_ICPR_BASE) = NVIC_IRQ8_17_MASK;

    g_ir.flags = 1;
}

ir_poll_result_t ir_poll(ir_decoded_t *out)
{
    if ((g_ir.flags & 1U) != 0U) {
        return IR_POLL_ACTIVE;
    }

    ir_poll_result_t result = IR_POLL_REARM;
    if (g_ir.count >= 4U) {
        uint16_t intervals[IR_MAX_INTERVALS];
        uint8_t count = g_ir.count;
        for (uint32_t i = 0U; i < (uint32_t)count; ++i) {
            intervals[i] = g_ir.intervals[i];
        }
        ir_decoded_t decoded;
        bool ok = ir_decode_frame(intervals, count, &decoded);
        bool duplicate = false;
        if (ok) {
            if (decoded.repeat == 0U) {
                uint32_t now = board_tick_5ms();
                duplicate = same_frame(&decoded)
                    && (uint32_t)(now - g_last_frame.tick)
                       <= IR_DUPLICATE_WINDOW_TICKS;
                remember_frame(&decoded, now);
            }
            if (duplicate) {
                return IR_POLL_DUPLICATE;
            }
            g_last_decoded = decoded;
            g_last_decoded_valid = 1U;
            /* Keep the last valid protocol/timings/fields; a later rejected
             * capture only updates the error counter and have state. */
            g_info.have = 1U;
            g_info.protocol = decoded.protocol;
            g_info.bits = decoded.bits;
            g_info.lead_mark = decoded.lead_mark;
            g_info.lead_space = decoded.lead_space;
            g_info.bit_mark = decoded.bit_mark;
            g_info.bit_space = decoded.bit_space;
            g_info.frames++;
            if (decoded.repeat == 0U) {
                for (uint8_t i = (uint8_t)(IR_HISTORY_DEPTH - 1U); i > 0U; --i) {
                    g_history.entries[i] = g_history.entries[i - 1U];
                }
                g_history.entries[0].protocol = decoded.protocol;
                g_history.entries[0].address = decoded.address;
                g_history.entries[0].command = decoded.command;
                if (g_history.count < IR_HISTORY_DEPTH) {
                    ++g_history.count;
                }
            }
            if (out != 0) {
                *out = decoded;
            }
        } else {
            g_info.errors++;
        }
        result = ok ? IR_POLL_OK : IR_POLL_BAD;
    }
    return result;
}

void irq8_exti_handler(void)
{
    if ((EXTI_IMR & EXTI_IRQ_MASK) == 0UL) {
        return;
    }
    if ((EXTI_PR & EXTI_IRQ_MASK) == 0UL) {
        return;
    }
    EXTI_PR = EXTI_IRQ_MASK;

    if ((g_ir.flags & 1U) == 0U) {
        return;
    }

    TIM4_CR1 &= ~1UL;
    uint16_t captured = (uint16_t)(TIM4_CNT & 0xffffUL);
    uint8_t index = g_ir.count;
    if (index < IR_MAX_INTERVALS) {
        g_ir.intervals[index] = captured;
        ++index;
        g_ir.count = index;
    }
    TIM4_CNT = 0;

    if (index >= IR_MAX_INTERVALS) {
        g_ir.count = (uint8_t)IR_MAX_INTERVALS;
        g_ir.flags &= (uint8_t)~1U;
    } else {
        TIM4_CR1 |= 1UL;
    }
}

void irq17_tim4_handler(void)
{
    if ((TIM4_SR & 1UL) == 0UL) {
        return;
    }
    if ((TIM4_DIER & 1UL) == 0UL) {
        return;
    }
    uint32_t sr = TIM4_SR;
    TIM4_SR = sr & ~1UL;
    TIM4_CR1 &= ~1UL;
    g_ir.flags &= (uint8_t)~1U;
}
