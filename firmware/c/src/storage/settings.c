/* Runtime user settings: defaults, validation, stepping and serialization. */
#include "settings.h"

#include "config.h"
#include "i18n.h"

static openlcr_settings_t g_settings;

static uint8_t default_auto_off_code(void)
{
#if OPENLCR_DEFAULT_AUTO_OFF_MS <= 30000UL
    return (uint8_t)SETTINGS_AUTO_OFF_30S;
#elif OPENLCR_DEFAULT_AUTO_OFF_MS <= 60000UL
    return (uint8_t)SETTINGS_AUTO_OFF_60S;
#elif OPENLCR_DEFAULT_AUTO_OFF_MS <= 120000UL
    return (uint8_t)SETTINGS_AUTO_OFF_120S;
#elif OPENLCR_DEFAULT_AUTO_OFF_MS <= 300000UL
    return (uint8_t)SETTINGS_AUTO_OFF_300S;
#else
    return (uint8_t)SETTINGS_AUTO_OFF_OFF;
#endif
}

void settings_reset_defaults(void)
{
    g_settings.buzzer_on = (uint8_t)(OPENLCR_DEFAULT_BUZZER_ON ? 1U : 0U);
    g_settings.auto_off_code = default_auto_off_code();
    g_settings.continuity_code = (uint8_t)SETTINGS_CONT_10OHM;
    for (uint8_t i = 0U; i < 5U; ++i) {
        g_settings.reserved[i] = 0U;
    }
}

const openlcr_settings_t *settings_const(void)
{
    return &g_settings;
}

bool settings_validate(const openlcr_settings_t *s)
{
    if (s == 0) {
        return false;
    }
    if (s->buzzer_on > 1U) {
        return false;
    }
    if (s->auto_off_code >= (uint8_t)SETTINGS_AUTO_OFF_COUNT) {
        return false;
    }
    if (s->continuity_code >= (uint8_t)SETTINGS_CONT_COUNT) {
        return false;
    }
    for (uint8_t i = 0U; i < 5U; ++i) {
        if (s->reserved[i] != 0U) {
            return false;
        }
    }
    return true;
}

void settings_toggle_buzzer(void)
{
    g_settings.buzzer_on = (g_settings.buzzer_on != 0U) ? 0U : 1U;
}

void settings_step_auto_off(void)
{
    g_settings.auto_off_code =
        (uint8_t)((g_settings.auto_off_code + 1U) % (uint8_t)SETTINGS_AUTO_OFF_COUNT);
}

void settings_step_continuity(void)
{
    g_settings.continuity_code =
        (uint8_t)((g_settings.continuity_code + 1U) % (uint8_t)SETTINGS_CONT_COUNT);
}

uint16_t settings_continuity_ohms(void)
{
    static const uint16_t kThresh[4] = {5U, 10U, 50U, 100U};
    if (g_settings.continuity_code >= (uint8_t)SETTINGS_CONT_COUNT) {
        return 10U;
    }
    return kThresh[g_settings.continuity_code];
}

uint32_t settings_auto_off_ticks(void)
{
    uint32_t ms;
    switch ((settings_auto_off_t)g_settings.auto_off_code) {
    case SETTINGS_AUTO_OFF_30S:
        ms = 30000UL;
        break;
    case SETTINGS_AUTO_OFF_60S:
        ms = 60000UL;
        break;
    case SETTINGS_AUTO_OFF_120S:
        ms = 120000UL;
        break;
    case SETTINGS_AUTO_OFF_300S:
        ms = 300000UL;
        break;
    case SETTINGS_AUTO_OFF_OFF:
    default:
        return 0UL;
    }
    return ms / OPENLCR_TICK_MS;
}

const char *settings_buzzer_text(void)
{
    return LCR_TR(g_settings.buzzer_on ? STR_ON : STR_OFF);
}

bool settings_serialize(uint8_t out[SETTINGS_PAYLOAD_SIZE])
{
    if (out == 0 || !settings_validate(&g_settings)) {
        return false;
    }
    out[0] = g_settings.buzzer_on;
    out[1] = g_settings.auto_off_code;
    out[2] = g_settings.continuity_code;
    out[3] = 0U;
    out[4] = 0U;
    out[5] = 0U;
    out[6] = 0U;
    out[7] = 0U;
    return true;
}

bool settings_deserialize(const uint8_t in[SETTINGS_PAYLOAD_SIZE])
{
    if (in == 0) {
        return false;
    }
    openlcr_settings_t candidate;
    candidate.buzzer_on = in[0];
    candidate.auto_off_code = in[1];
    candidate.continuity_code = in[2];
    for (uint8_t i = 0U; i < 5U; ++i) {
        candidate.reserved[i] = in[3U + i];
    }
    if (!settings_validate(&candidate)) {
        return false;
    }
    g_settings = candidate;
    return true;
}
