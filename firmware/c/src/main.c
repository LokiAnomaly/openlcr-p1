/* OpenLCR-P1 application entry point and main loop.
 *
 * Flow:
 *   - boot: settings defaults/load, board/clock/timers, inputs, ADC, read-only
 *     calibration load, boot splash, then open-socket calibration if needed
 *   - 5 ms TIM6-paced loop, 20 ms debounced inputs, battery supervision
 *     (5 s low-battery countdown, two consecutive low samples), runtime
 *     configurable auto-off paused while a button is held
 *   - state machine: idle / busy-check / measure / zener-measure / dispatch
 *   - flat Tools menu on long-press MODE while idle (Extras, settings,
 *     diagnostics, calibration status/recalibrate, restore defaults, about)
 *   - Zener Diode mode (PF6, reverse-insertion warning) and IR capture;
 *     IR History TEST resets IR info/history memory
 *   - Extras Battery opens a high-Z ready screen; TEST runs a brief safe
 *     external-battery measurement (never the 500-sample sink window)
 *   - PB3 brackets measurement and the complete calibration flow (including
 *     the open-socket check)
 *
 * No probe code calls stock machine code.
 */
#include "adc.h"
#include "board.h"
#include "calibration.h"
#include "inputs.h"
#include "ir.h"
#include "lcd.h"
#include "manual.h"
#include "math.h"
#include "measure.h"
#include "measure_extra.h"
#include "config.h"
#include "menu.h"
#include "probe.h"
#include "regs.h"
#include "settings.h"
#include "storage.h"

#define BATTERY_PERIOD_TICKS 200UL /* 1 s at 5 ms */

typedef enum {
    APP_STATE_IDLE = 0,
    APP_STATE_BUSY_CHECK = 1,
    APP_STATE_MEASURE = 2,
    APP_STATE_ZENER_MEASURE = 3,
    APP_STATE_DISPATCH = 4,
} app_state_t;

static uint8_t g_state;
static uint8_t g_busy;
static uint8_t g_screen_state; /* 0 = idle/status screen needs drawing */
static uint8_t g_ir_active;
static uint32_t g_idle_ticks;
static uint8_t g_auto_expired;
static uint32_t g_bat_last_tick;
static uint8_t g_low_power;
static uint8_t g_low_seconds;
static uint8_t g_bat_low_count;
#if OPENLCR_FEATURE_MENU
static uint8_t g_menu_active;
static uint8_t g_menu_switch_state;
#endif
static uint8_t g_battery_active;
#define IR_SCREEN_WAVE    0U
#define IR_SCREEN_INFO    1U
#define IR_SCREEN_HISTORY 2U
#define IR_SCREEN_COUNT   3U
static ir_decoded_t g_ir_last;
static uint8_t g_ir_has_last;
static uint8_t g_ir_screen;

static void run_battery_measurement(void);

static void draw_boot_splash(void)
{
    ui_draw_startup_screen();
    /* Backlight stays blank through panel init/clear and splash drawing;
     * light the already-complete splash, then hold it for 1 s like stock. */
    lcr_lcd_backlight(true);
    lcr_delay_ms(1000U);
}

/* Calibration flow used at first boot (missing/invalid record) and by
 * Tools -> Calibration.  Stock's "insert short connector / pull out short
 * connector" steps do not contribute any measurement to the stored payload:
 * only the open-probe ADC reference and the three open-probe timed paths are
 * used.  The prompt therefore asks the user to keep all sockets open, verify
 * all three pairs read open, and let MODE skip.  All values are validated;
 * an implausible result falls back to stock defaults (scale 4940, zero timing
 * offsets) instead of persisting corrupted calibration. */
static void calibration_wait_buttons_release(void)
{
    while (input_mode_pressed() || input_test_pressed()) {
        lcr_delay_ms(10U);
    }
}

static bool calibration_save_current(bool valid)
{
    g_cal_valid = valid;
    return calibration_save_safe_record();
}

static void calibration_restore_payload(const uint8_t payload[16],
                                        uint16_t scale, bool valid)
{
    for (uint32_t i = 0U; i < 16U; ++i) {
        g_cal_payload[i] = payload[i];
    }
    adc_set_scale(scale);
    g_cal_valid = valid;
}

static bool run_calibration_flow(void)
{
    g_measure.sample_count = 10U;
    measure_reset_all_results();
    uint8_t prev_payload[16];
    for (uint32_t i = 0U; i < 16U; ++i) {
        prev_payload[i] = g_cal_payload[i];
    }
    uint16_t prev_scale = adc_get_scale();
    bool had_valid_record = g_cal_valid;

    ui_draw_calibration_screen(7U);
    /* PB3 brackets the whole calibration flow, including the open-probe
     * check.  Without this, the first post-flash boot could see floating
     * probe readings inside the pair-shorted window and wait forever. */
    GPIOB_BSRR = (1UL << 3);
    lcr_delay_ms(20U);
    uint8_t open_hits = 0U;
    for (;;) {
        if (input_mode_pressed()) {
            calibration_wait_buttons_release();
            GPIOB_BRR = (1UL << 3);
            if (had_valid_record) {
                calibration_restore_payload(prev_payload, prev_scale, true);
            } else {
                /* Remember a boot-time skip so the prompt does not recur. */
                calibration_apply_defaults();
                (void)calibration_save_current(true);
            }
            return false;
        }
        if (calibration_short_state() == 0U) {
            ++open_hits;
            if (open_hits >= 3U) {
                break;
            }
        } else {
            open_hits = 0U;
        }
        lcr_delay_ms(100U);
    }

    ui_draw_calibration_screen(8U);
    bool ok = calibration_run_open_calibration(10U);
    if (ok) {
        (void)calibration_save_current(true);
        ui_draw_calibration_screen(9U);
    } else if (had_valid_record) {
        calibration_restore_payload(prev_payload, prev_scale, true);
        ui_draw_calibration_screen(11U);
    } else {
        calibration_apply_defaults();
        (void)calibration_save_current(true);
        ui_draw_calibration_screen(10U);
    }
    GPIOB_BRR = (1UL << 3); /* PB3 low after calibration */
    lcr_delay_ms(800U);
    return ok;
}

static void set_pf6(bool high)
{
    if (high) {
        GPIOF_BSRR = LCR_ZENER_EN_PIN;
    } else {
        GPIOF_BRR = LCR_ZENER_EN_PIN;
    }
}

static bool zener_enabled(void)
{
    return (g_measure.zener_flags & 1U) != 0U;
}

static void draw_ir_current_page(bool wave_full)
{
    if (g_ir_screen == IR_SCREEN_INFO) {
        ir_info_t info;
        ir_get_info(&info);
        ui_draw_ir_info(&info);
    } else if (g_ir_screen == IR_SCREEN_HISTORY) {
        ir_history_t history;
        ir_get_history(&history);
        ui_draw_ir_history(&history);
    } else if (g_ir_has_last != 0U) {
        if (wave_full) {
            ui_reset_ir_result_screen();
        }
        ui_draw_ir_result(&g_ir_last, wave_full);
    } else if (wave_full) {
        ui_reset_ir_result_screen();
        render_identification_status(0U, 2U);
    }
}

static void ir_handle_poll(void)
{
    ir_decoded_t decoded;
    ir_poll_result_t poll = ir_poll(&decoded);
    if (poll == IR_POLL_OK) {
        g_ir_last = decoded;
        g_ir_has_last = 1U;
        if (decoded.repeat == 0U && settings_const()->buzzer_on != 0U) {
            lcr_beep_schedule(30U);
        }
        if (g_ir_screen == IR_SCREEN_WAVE) {
            ui_draw_ir_result(&decoded, false);
        } else {
            draw_ir_current_page(false);
        }
        ir_arm();
    } else if (poll == IR_POLL_BAD) {
        /* Stock failure path silently re-arms and leaves the waveform screen
         * alone; the info page refreshes its error count. */
        if (g_ir_screen == IR_SCREEN_INFO) {
            draw_ir_current_page(false);
        }
        ir_arm();
    } else if (poll == IR_POLL_REARM) {
        ir_arm();
    }
}

/* MODE in IR mode cycles waveform -> IR Info -> IR History -> waveform. */
static void ir_advance_screen(void)
{
    g_ir_screen = (uint8_t)((g_ir_screen + 1U) % IR_SCREEN_COUNT);
    draw_ir_current_page(g_ir_screen == IR_SCREEN_WAVE);
    g_screen_state = 1U;
}

static void battery_stop(void)
{
    g_battery_active = 0U;
}

static void power_off_long_press(void)
{
    /* Stock event 37: blank display/backlight/PF6 immediately, wait for the
     * TEST long-release event, then release the PA8 power latch. */
    manual_stop();
    battery_stop();
    lcr_lcd_clear(0U);
    lcr_lcd_backlight(false);
    set_pf6(false);
    inputs_set_busy(true);
    input_clear_events();
    while (input_test_pressed()) {
        lcr_delay_ms(10U);
    }
    lcr_power_off();
}

static void start_measurement_cycle(void)
{
    measure_cancel_reset();
    g_busy = 1U;
    inputs_set_busy(true);
    g_idle_ticks = 0UL;
    g_auto_expired = 0U;
    g_state = (uint8_t)APP_STATE_BUSY_CHECK;
}

static void toggle_zener_mode(void)
{
    bool turning_on = !zener_enabled();
    if (turning_on) {
        g_measure.zener_flags |= 1U;
        set_pf6(true);
    } else {
        g_measure.zener_flags &= (uint8_t)~1U;
        set_pf6(false);
    }
    g_screen_state = 0U;
    g_idle_ticks = 0UL;
    g_auto_expired = 0U;
    if (turning_on) {
        /* Stock clears EXTI bit 11 when entering Zener mode. */
        ir_disable();
        g_ir_active = 0U;
    }
}

static void update_mode_and_screen(void)
{
    bool ir_switch = input_ir_switch_high();
    if (ir_switch || zener_enabled()) {
        manual_stop();
        battery_stop();
    }
    /* PC14 high selects IR mode: never keep Zener excitation active there. */
    if (ir_switch && zener_enabled()) {
        g_measure.zener_flags &= (uint8_t)~1U;
        set_pf6(false);
        g_screen_state = 0U;
    }
    bool want_ir = ir_switch;
    if (want_ir != (g_ir_active != 0U)) {
        g_ir_active = want_ir ? 1U : 0U;
        g_screen_state = 0U;
        if (!zener_enabled()) {
            g_idle_ticks = 0UL;
            g_auto_expired = 0U;
        }
        if (want_ir) {
            g_ir_screen = IR_SCREEN_WAVE;
            g_ir_has_last = 0U;
            ir_reset_info();
            ui_reset_ir_result_screen();
            ir_arm();
        } else {
            ir_disable();
            g_ir_screen = IR_SCREEN_WAVE;
        }
    }

    if (zener_enabled()) {
        if (g_ir_active != 0U) {
            ir_disable();
            g_ir_active = 0U;
        }
        if (g_screen_state == 0U) {
            render_identification_status(0U, 3U);
            g_screen_state = 1U;
        }
    } else if (g_ir_active != 0U) {
        if (g_screen_state == 0U) {
            ui_reset_ir_result_screen();
            render_identification_status(0U, 2U);
            g_screen_state = 1U;
        }
        ir_handle_poll();
    } else {
        if (g_screen_state == 0U) {
            if (g_battery_active != 0U) {
                ui_draw_battery_ready();
            } else if (manual_mode_active()) {
                manual_request_redraw();
            } else {
                render_identification_status(0U, 1U);
            }
            g_screen_state = 1U;
        }
    }
}

static void enter_low_power(void)
{
    manual_stop();
    battery_stop();
    g_low_power = 1U;
    g_low_seconds = OPENLCR_LOW_BATTERY_SECONDS;
#if OPENLCR_FEATURE_MENU
    menu_flush_settings();
    g_menu_active = 0U;
#endif
    inputs_set_busy(true);
    input_clear_events();
    g_bat_last_tick = board_tick_5ms();
    ui_draw_low_power_screen(g_low_seconds);
}

static void handle_low_power(uint32_t now)
{
    if (input_test_pressed()) {
        lcr_delay_ms(1500U);
        lcr_power_off();
    }
    if ((uint32_t)(now - g_bat_last_tick) >= BATTERY_PERIOD_TICKS) {
        g_bat_last_tick = now;
        if (g_low_seconds > 0U) {
            --g_low_seconds;
        }
        ui_update_low_power_seconds(g_low_seconds);
        if (g_low_seconds == 0U) {
            lcr_delay_ms(100U);
            lcr_power_off();
        }
    }
}

#if OPENLCR_FEATURE_MENU
/* Enter the flat Tools overlay from the normal idle/result screen.  Opening
 * the overlay turns off Zener excitation and disarms IR capture; on exit the
 * normal mode screen is redrawn from the current switch state. */
static void enter_menu(void)
{
    manual_stop();
    battery_stop();
    if (zener_enabled()) {
        g_measure.zener_flags &= (uint8_t)~1U;
        set_pf6(false);
    }
    if (g_ir_active != 0U) {
        ir_disable();
        g_ir_active = 0U;
    }
    g_ir_screen = IR_SCREEN_WAVE;
    g_menu_active = 1U;
    g_menu_switch_state = input_ir_switch_high() ? 1U : 0U;
    g_idle_ticks = 0UL;
    g_auto_expired = 0U;
    menu_open();
}
#endif

static void state_idle(uint8_t event)
{
    bool start_measure = false;
    bool ir_screen_step = false;

#if OPENLCR_FEATURE_MENU
    if (event == INPUT_EVENT_MODE_LONG) {
        enter_menu();
        return;
    }
#endif
    if (event == INPUT_EVENT_TEST_SHORT) {
        if (zener_enabled()) {
            start_measure = true;
        } else if (input_ir_switch_high()) {
            if (g_ir_screen == IR_SCREEN_HISTORY) {
                ir_reset_info();
                g_ir_has_last = 0U;
                draw_ir_current_page(false);
            }
        } else if (g_battery_active != 0U) {
            g_idle_ticks = 0UL;
            g_auto_expired = 0U;
            run_battery_measurement();
            return;
        } else if (manual_mode_active()) {
            g_idle_ticks = 0UL;
            g_auto_expired = 0U;
            manual_toggle_hold();
        } else {
            start_measure = true;
        }
    } else if (event == INPUT_EVENT_MODE_SHORT) {
        if (g_battery_active != 0U) {
            battery_stop();
            g_screen_state = 0U;
        } else if (manual_mode_active()) {
            (void)manual_handle_mode_short();
        } else if (input_ir_switch_high()) {
            /* Handled after update_mode_and_screen so IR is active first. */
            ir_screen_step = true;
        } else {
            toggle_zener_mode();
        }
    }

    update_mode_and_screen();
    if (ir_screen_step) {
        ir_advance_screen();
    }

    if (start_measure) {
        start_measurement_cycle();
        return;
    }
    if (g_auto_expired != 0U) {
        manual_stop();
        battery_stop();
        lcr_power_off();
    }
}

static void state_busy_check(void)
{
    if (g_busy == 0U) {
        g_state = (uint8_t)APP_STATE_IDLE;
        return;
    }
    if (zener_enabled()) {
        g_state = (uint8_t)APP_STATE_ZENER_MEASURE;
        render_identification_status(0U, 4U);
        GPIOB_BSRR = (1UL << 3); /* PB3 relay/frontend active for measurement */
        measure_reset_all_results();
    } else if (input_ir_switch_high()) {
        g_busy = 0U;
        inputs_set_busy(false);
        g_state = (uint8_t)APP_STATE_IDLE;
    } else {
        g_state = (uint8_t)APP_STATE_MEASURE;
        render_identification_status(0U, 4U);
        GPIOB_BSRR = (1UL << 3); /* PB3 relay/frontend active for measurement */
        measure_reset_all_results();
    }
}

/* TEST pressed during the automatic component scan cancels it: discharge the
 * probes, wait for button release, release PB3 and return to idle. */
static void abort_measurement_cleanup(void)
{
    if (zener_enabled()) {
        g_measure.zener_flags &= (uint8_t)~1U;
        set_pf6(false);
    }
    discharge_probes(false);
    while (input_test_pressed()) {
        lcr_delay_ms(10U);
    }
    measure_cancel_reset();
    measure_reset_all_results();
    inputs_set_busy(false);
    input_clear_events();
    GPIOB_BRR = (1UL << 3); /* PB3 low: relay/frontend idle */
    g_busy = 0U;
    g_state = (uint8_t)APP_STATE_IDLE;
    g_screen_state = 0U;
    g_idle_ticks = 0UL;
    g_auto_expired = 0U;
    g_bat_last_tick = board_tick_5ms();
    g_measure.sample_count = 10U;
}

static void cancel_beep(void)
{
    if (settings_const()->buzzer_on != 0U) {
        lcr_beep_schedule(20U);
    }
}

static bool cancel_measurement_if_requested(void)
{
    if (!measure_cancelled()) {
        return false;
    }
    cancel_beep();
    abort_measurement_cleanup();
    return true;
}

static void enter_battery_mode(void)
{
    measure_reset_all_results();
    probe_configure(0x1000U);
    GPIOB_BRR = (1UL << 3);
    g_battery_active = 1U;
    g_screen_state = 0U;
    g_idle_ticks = 0UL;
    g_auto_expired = 0U;
}

static void run_battery_measurement(void)
{
    measure_reset_all_results();
    measure_cancel_reset();
    inputs_set_busy(true);
    input_clear_events();
    ui_draw_battery_status(STR_MEASURING);
    GPIOB_BSRR = (1UL << 3);
    bool ok = measure_external_battery(true);
    if (measure_cancelled()) {
        cancel_beep();
        while (input_test_pressed()) {
            lcr_delay_ms(10U);
        }
        measure_reset_all_results();
        g_screen_state = 0U;
    } else {
        if (ok) {
            render_battery_result();
        } else {
            ui_draw_battery_status(STR_MANUAL_OPEN);
        }
        g_screen_state = 1U;
    }
    measure_cancel_reset();
    GPIOB_BRR = (1UL << 3);
    inputs_set_busy(false);
    input_clear_events();
    g_idle_ticks = 0UL;
    g_auto_expired = 0U;
    g_bat_last_tick = board_tick_5ms();
}

static void state_measure(void)
{
    if (g_measure.class_id == 0U) {
        measure_component_scan();
    }
    if (cancel_measurement_if_requested()) {
        return;
    }
    g_state = (uint8_t)APP_STATE_DISPATCH;
}

static void state_zener_measure(void)
{
    if (g_busy != 0U) {
        /* Zener sample count is compile-time configurable (stock default 10). */
        g_measure.sample_count = (uint8_t)OPENLCR_ZENER_SAMPLES;
        zener_sample_and_scale();
        g_measure.sample_count = 10U;
        if (cancel_measurement_if_requested()) {
            return;
        }
    }
    g_state = (uint8_t)APP_STATE_DISPATCH;
}

static void state_dispatch(void)
{
    if (cancel_measurement_if_requested()) {
        return;
    }
    measure_dispatch_render();
    if (cancel_measurement_if_requested()) {
        return;
    }
    if (settings_const()->buzzer_on != 0U) {
        lcr_beep_schedule(100U);
    }
    g_auto_expired = 0U;
    g_idle_ticks = 0UL;
    g_bat_last_tick = board_tick_5ms();
    g_busy = 0U;
    inputs_set_busy(false);
    g_state = (uint8_t)APP_STATE_IDLE;
    GPIOB_BRR = (1UL << 3); /* stock 0x0800BD2A: PB3 low after result dispatch */
}

int main(void)
{
    settings_reset_defaults();
    lcr_init();
    lcr_lcd_init(1); /* clears GRAM black; backlight stays off until splash drawn */
    inputs_init();
    adc_init_safe();
    calibration_load_read_only();
    (void)storage_load_settings(); /* keep factory defaults if absent/corrupt */
    ir_init_hw();
    ir_disable();
    measure_reset_all_results();
    GPIOB_BRR = (1UL << 3); /* idle PB3 low after state initialization */
    g_measure.zener_flags = 0U;
    g_measure.zener_value = 0U;
    g_measure.sample_count = 10U;
    g_measure.class_id = 0U;

#if OPENLCR_FEATURE_MENU
    g_menu_active = 0U;
#endif

    g_state = (uint8_t)APP_STATE_IDLE;
    g_busy = 0U;
    g_screen_state = 0U;
    g_ir_active = 0U;
    g_battery_active = 0U;
    g_idle_ticks = 0UL;
    g_auto_expired = 0U;
    g_low_power = 0U;
    g_low_seconds = OPENLCR_LOW_BATTERY_SECONDS;

    board_irq_enable();
    draw_boot_splash();
    set_pf6(false);
    if (!g_cal_valid) {
        inputs_set_busy(true);
        input_clear_events();
        (void)run_calibration_flow();
        inputs_set_busy(false);
        input_clear_events();
    }
#if OPENLCR_FEATURE_SERIAL_DIAG
    lcr_uart_puts(OPENLCR_VERSION_STRING " C firmware\r\n");
#endif

    g_bat_last_tick = board_tick_5ms();
    uint32_t last_tick = g_bat_last_tick;

    for (;;) {
        lcr_delay_ms(5U);
        uint32_t now = board_tick_5ms();
        uint32_t delta = (uint32_t)(now - last_tick);
        last_tick = now;

        inputs_tick_5ms();
        if (input_mode_pressed() || input_test_pressed()) {
            g_idle_ticks = 0UL;
            g_auto_expired = 0U;
        }

        /* Auto-power-off idle tick accounting (runtime setting; 0 = off).
         * The timer applies consistently everywhere; select Off or a longer
         * preset for extended sessions in any mode. */
        if (delta != 0UL) {
            uint32_t auto_ticks = settings_auto_off_ticks();
            if (auto_ticks == 0UL) {
                g_idle_ticks = 0UL;
                g_auto_expired = 0U;
            } else if (g_auto_expired == 0U) {
                g_idle_ticks += delta;
                if (g_idle_ticks >= auto_ticks) {
                    g_auto_expired = 1U;
                }
            }
        }

        if (g_low_power != 0U) {
            handle_low_power(now);
            continue;
        }

        if ((uint32_t)(now - g_bat_last_tick) >= BATTERY_PERIOD_TICKS) {
            g_bat_last_tick = now;
            uint16_t scaled = adc_average_scaled(LCR_ADC_CH_BATTERY, 12U, 10U);
            uint32_t bval = (uint32_t)scaled * 2UL;
            if (bval != 0UL && bval <= 3300UL) {
                if (++g_bat_low_count >= 2U) {
                    g_bat_low_count = 0U;
                    enter_low_power();
                    continue;
                }
            } else {
                g_bat_low_count = 0U;
            }
        }

        uint8_t event = input_pop_event();
        if (event != 0U) {
            g_idle_ticks = 0UL;
            g_auto_expired = 0U;
        }
        if (event == INPUT_EVENT_TEST_LONG) {
#if OPENLCR_FEATURE_MENU
            if (g_menu_active == 0U)
#endif
            {
                menu_flush_settings();
                power_off_long_press();
            }
        }
#if OPENLCR_FEATURE_MENU
        if (g_menu_active != 0U) {
            /* A deliberate IR/transistor switch flip leaves the menu and
             * goes straight to that mode. */
            if ((input_ir_switch_high() ? 1U : 0U) != g_menu_switch_state) {
                menu_flush_settings();
                g_menu_active = 0U;
                g_screen_state = 0U;
                g_idle_ticks = 0UL;
                g_auto_expired = 0U;
                g_bat_last_tick = board_tick_5ms();
                continue;
            }
            if (event != 0U) {
                g_idle_ticks = 0UL;
                g_auto_expired = 0U;
                menu_result_t result = menu_handle_event(event);
                if (result != MENU_RESULT_CONTINUE) {
                    menu_flush_settings();
                    g_menu_active = 0U;
                    g_screen_state = 0U;
                    if (result == MENU_RESULT_RECALIBRATE) {
                        inputs_set_busy(true);
                        input_clear_events();
                        (void)run_calibration_flow();
                        inputs_set_busy(false);
                        input_clear_events();
                        g_idle_ticks = 0UL;
                        g_auto_expired = 0U;
                        g_bat_last_tick = board_tick_5ms();
                    } else if (result == MENU_RESULT_OPEN) {
                        manual_start(menu_open_mode());
                    } else if (result == MENU_RESULT_BATTERY) {
                        enter_battery_mode();
                    }
                }
            }
            menu_tick_5ms();
            if (g_auto_expired != 0U) {
                menu_flush_settings();
                manual_stop();
                battery_stop();
                lcr_power_off();
            }
            continue;
        }
#endif

        switch ((app_state_t)g_state) {
        case APP_STATE_IDLE:
            state_idle(event);
            break;
        case APP_STATE_BUSY_CHECK:
            state_busy_check();
            break;
        case APP_STATE_MEASURE:
            state_measure();
            break;
        case APP_STATE_ZENER_MEASURE:
            state_zener_measure();
            break;
        case APP_STATE_DISPATCH:
            state_dispatch();
            break;
        default:
            g_state = (uint8_t)APP_STATE_IDLE;
            break;
        }

#if OPENLCR_FEATURE_MENU
        if (g_menu_active == 0U)
#endif
        {
            if (g_state == (uint8_t)APP_STATE_IDLE && !zener_enabled()
                && !input_ir_switch_high() && manual_mode_active()) {
                manual_service(now);
            }
        }
    }
}
