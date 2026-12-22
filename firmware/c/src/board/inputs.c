/* PC13 TEST, PF7 MODE, and PC14 transistor/IR switch inputs (all pull-up).
 *
 * The application calls inputs_tick_5ms() every 5 ms from its TIM6-paced main
 * loop.  A button must read the same for four consecutive samples (20 ms) to
 * debounce, then emits a short event on release unless it was held for 1 s
 * (200 ticks), which emits a long event first.  Events go into a bounded
 * 20-entry ring.  While busy (measurement/calibration) sampling is paused and
 * events are discarded. */
#include "inputs.h"
#include "board.h"
#include "settings.h"

#define INPUT_DEBOUNCE_TICKS 4U
#define INPUT_LONG_TICKS     200U
#define EVENT_QUEUE_SIZE     20U

static uint8_t g_raw_latched;
static uint8_t g_debounced;
static uint8_t g_debounce_count;
static bool g_busy;
static bool g_pc_mode;
static uint8_t g_btn_pressed[2];
static uint8_t g_btn_long_sent[2];
static uint16_t g_btn_hold[2];
static uint8_t g_event_queue[EVENT_QUEUE_SIZE];
static uint8_t g_event_head;
static uint8_t g_event_tail;
static uint8_t g_event_count;

void inputs_init(void)
{
    /* PC13 (TEST) and PC14 (transistor/IR switch) inputs with pull-up. */
    GPIOC_MODER &= ~(LCR_BTN_TEST_FIELDS | LCR_IR_SWITCH_FIELDS);
    GPIOC_PUPDR = (GPIOC_PUPDR & ~(LCR_BTN_TEST_FIELDS | LCR_IR_SWITCH_FIELDS))
                  | LCR_BTN_TEST_PULLUP | LCR_IR_SWITCH_PULLUP;

    /* PF7 (MODE) input with pull-up; PF6 atom stays low. */
    GPIOF_MODER &= ~LCR_BTN_MODE_FIELDS;
    GPIOF_PUPDR = (GPIOF_PUPDR & ~LCR_BTN_MODE_FIELDS) | LCR_BTN_MODE_PULLUP;

    g_raw_latched = 0;
    g_debounced = 0;
    g_debounce_count = 0;
    g_busy = false;
    g_event_head = 0;
    g_event_tail = 0;
    g_event_count = 0;
    for (uint8_t i = 0U; i < 2U; ++i) {
        g_btn_pressed[i] = 0;
        g_btn_long_sent[i] = 0;
        g_btn_hold[i] = 0;
    }
}

uint8_t lcr_buttons_read_raw(void)
{
    uint8_t raw = 0;
    if ((GPIOC_IDR & LCR_BTN_TEST_PIN) == 0UL) {
        raw |= 1U;
    }
    if ((GPIOF_IDR & LCR_BTN_MODE_PIN) == 0UL) {
        raw |= 2U;
    }
    return raw;
}

bool input_test_pressed(void)
{
    return (GPIOC_IDR & LCR_BTN_TEST_PIN) == 0UL;
}

bool input_mode_pressed(void)
{
    return (GPIOF_IDR & LCR_BTN_MODE_PIN) == 0UL;
}

bool input_ir_switch_high(void)
{
    return (GPIOC_IDR & LCR_IR_SWITCH_PIN) != 0UL;
}

static void event_push(uint8_t event)
{
    if (g_event_count >= EVENT_QUEUE_SIZE) {
        return; /* full queue: drop newest like a bounded ring */
    }
    g_event_queue[g_event_head] = event;
    g_event_head = (uint8_t)((g_event_head + 1U) % EVENT_QUEUE_SIZE);
    ++g_event_count;
}

static void button_fsm_step(void)
{
    static const uint8_t short_ev[2] = {INPUT_EVENT_TEST_SHORT, INPUT_EVENT_MODE_SHORT};
    static const uint8_t long_ev[2] = {INPUT_EVENT_TEST_LONG, INPUT_EVENT_MODE_LONG};
    static const uint8_t rel_ev[2] = {INPUT_EVENT_TEST_REL, INPUT_EVENT_MODE_REL};

    for (uint8_t btn = 0U; btn < 2U; ++btn) {
        uint8_t mask = (uint8_t)(1U << btn);
        bool curr = (g_debounced & mask) != 0U;
        if (curr) {
            if (!g_btn_pressed[btn]) {
                g_btn_pressed[btn] = 1U;
                g_btn_hold[btn] = 0U;
                g_btn_long_sent[btn] = 0U;
                if (!g_pc_mode && settings_const()->buzzer_on != 0U) {
                    lcr_beep_schedule(20U);
                }
            } else if (g_btn_hold[btn] < 0xffffU) {
                ++g_btn_hold[btn];
            }
            if (!g_btn_long_sent[btn] && g_btn_hold[btn] >= INPUT_LONG_TICKS) {
                g_btn_long_sent[btn] = 1U;
                event_push(long_ev[btn]);
            }
        } else if (g_btn_pressed[btn]) {
            if (g_btn_long_sent[btn]) {
                event_push(rel_ev[btn]);
            } else {
                event_push(short_ev[btn]);
            }
            g_btn_pressed[btn] = 0U;
            g_btn_long_sent[btn] = 0U;
            g_btn_hold[btn] = 0U;
        }
    }
}

void inputs_tick_5ms(void)
{
    if (g_busy) {
        return;
    }
    uint8_t raw = lcr_buttons_read_raw();
    if (raw != g_raw_latched) {
        g_raw_latched = raw;
        g_debounce_count = 0U;
    } else {
        if (g_debounce_count < 255U) {
            ++g_debounce_count;
        }
        if (g_debounce_count >= INPUT_DEBOUNCE_TICKS) {
            g_debounced = raw;
            g_debounce_count = 0U;
        }
    }
    button_fsm_step();
}

void inputs_set_pc_mode(bool on)
{
    g_pc_mode = on;
}

void inputs_set_busy(bool busy)
{
    if (busy) {
        g_busy = true;
        input_clear_events();
    } else {
        if (g_busy) {
            g_raw_latched = lcr_buttons_read_raw();
            g_debounce_count = 36U;
        }
        g_busy = false;
    }
}

uint8_t input_pop_event(void)
{
    if (g_event_count == 0U) {
        return 0U;
    }
    uint8_t ev = g_event_queue[g_event_tail];
    g_event_tail = (uint8_t)((g_event_tail + 1U) % EVENT_QUEUE_SIZE);
    --g_event_count;
    return ev;
}

void input_clear_events(void)
{
    g_event_head = 0;
    g_event_tail = 0;
    g_event_count = 0;
}
