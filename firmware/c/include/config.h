/* OpenLCR-P1 compile-time configuration.
 *
 * Everything that selects a build profile lives here: firmware version,
 * build date, localization, optional features and factory defaults.  Runtime
 * user settings (buzzer, auto-off, averaging, test mode, continuity threshold)
 * are stored in the safe flash record; defaults apply on a fresh/restored device.
 *
 * Override any setting from the compiler command line with -DNAME=value.
 */
#ifndef OPENLCR_C_CONFIG_H
#define OPENLCR_C_CONFIG_H

/* --------------------------------------------------------------------------
 * Firmware identity
 * -------------------------------------------------------------------------- */
#define OPENLCR_VERSION          "0.12.0"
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

/* Stock USART1 "Check Pin" diagnostic chatter.  Off by default: standalone
 * measurements must not be delayed by 115200-baud UART writes and the serial
 * link is reserved for the future Linux companion protocol. */
#ifndef OPENLCR_FEATURE_SERIAL_DIAG
#define OPENLCR_FEATURE_SERIAL_DIAG 0
#endif

/* Read-only boot calibration report on USART1 (requires SERIAL_DIAG). */
#ifndef OPENLCR_FEATURE_CAL_REPORT
#define OPENLCR_FEATURE_CAL_REPORT 0
#endif

/* PB8/TIM8_CH1 2.7 kHz buzzer beeps on TEST start and result dispatch. */
#ifndef OPENLCR_FEATURE_TEST_BEEP
#define OPENLCR_FEATURE_TEST_BEEP 1
#endif

/* Flat Tools overlay opened by holding MODE/ZENER while idle.  Every entry is
 * functional; settings save together with calibration on the safe flash page. */
#ifndef OPENLCR_FEATURE_MENU
#define OPENLCR_FEATURE_MENU 1
#endif

/* --------------------------------------------------------------------------
 * Experimental full-flash profile
 * Reclaims the final 512-byte stock calibration page 0x0800FE00-0x08010000
 * (and the safe storage page below it) as application space.  Persistent
 * calibration/settings flash storage is compiled out for this profile.
 * The standard production build keeps this at 0.
 * -------------------------------------------------------------------------- */
#ifndef OPENLCR_FULL_FLASH
#define OPENLCR_FULL_FLASH 0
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
