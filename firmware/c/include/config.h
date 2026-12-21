/* OpenLCR-P1 compile-time configuration.
 *
 * Everything that selects a build profile lives here: firmware version,
 * build date, localization, optional features and factory defaults.  Runtime
 * user settings (buzzer, auto-off, continuity threshold) are stored in the
 * final-page persistence record; defaults apply on a fresh/restored device.
 *
 * Override any setting from the compiler command line with -DNAME=value.
 */
#ifndef OPENLCR_C_CONFIG_H
#define OPENLCR_C_CONFIG_H

/* --------------------------------------------------------------------------
 * Firmware versioning
 * -------------------------------------------------------------------------- */
#define OPENLCR_VERSION          "0.13.1"
#define OPENLCR_VERSION_STRING   "OpenLCR v" OPENLCR_VERSION
/* Compile date shown on the About page.  Uses the compiler's __DATE__ by
 * default; release tests can pin it with -DOPENLCR_BUILD_DATE="..." to
 * reproduce a reviewed artifact byte-for-byte. */
#ifndef OPENLCR_BUILD_DATE
#define OPENLCR_BUILD_DATE       __DATE__
#endif

/* --------------------------------------------------------------------------
 * Localization (one language per firmware image)
 * Select with -DOPENLCR_LANG=OPENLCR_LANG_xx or by editing the default.
 * Each language provides its own string table in firmware/c/src/ui/i18n.c.
 * -------------------------------------------------------------------------- */
#define OPENLCR_LANG_EN 1

#ifndef OPENLCR_LANG
#define OPENLCR_LANG OPENLCR_LANG_EN
#endif

/* --------------------------------------------------------------------------
 * Optional features
 * -------------------------------------------------------------------------- */

/* Stock USART1 "Check Pin" diagnostic chatter and UART initialization.
 * Off by default: the serial link is reserved for the future PC companion
 * mode; enabling this compiles the stock diagnostics and USART1 bring-up. */
#ifndef OPENLCR_FEATURE_SERIAL_DIAG
#define OPENLCR_FEATURE_SERIAL_DIAG 0
#endif

/* Zener ADC sample count (stock default is 10). */
#ifndef OPENLCR_ZENER_SAMPLES
#define OPENLCR_ZENER_SAMPLES 10U
#endif

/* Measurement blocks averaged for Continuity/Live R (1 = fastest). */
#ifndef OPENLCR_MANUAL_AVG_CYCLES
#define OPENLCR_MANUAL_AVG_CYCLES 1U
#endif

/* PB8/TIM8_CH1 2.7 kHz buzzer beeps on TEST start and result dispatch. */
#ifndef OPENLCR_FEATURE_TEST_BEEP
#define OPENLCR_FEATURE_TEST_BEEP 1
#endif

/* Flat Tools overlay opened by holding MODE/ZENER while idle.  Every entry is
 * functional; settings save together with calibration on the final flash page. */
#ifndef OPENLCR_FEATURE_MENU
#define OPENLCR_FEATURE_MENU 1
#endif

/* --------------------------------------------------------------------------
 * Factory defaults for runtime settings (config/defaults for flash record)
 * -------------------------------------------------------------------------- */
#define OPENLCR_DEFAULT_BUZZER_ON       1
#define OPENLCR_DEFAULT_AUTO_OFF_MS     60000UL

/* Timing / power constants used by the application loop. */
#define OPENLCR_LOW_BATTERY_SECONDS     5U
#define OPENLCR_TICK_MS                 5U

#endif /* OPENLCR_C_CONFIG_H */
