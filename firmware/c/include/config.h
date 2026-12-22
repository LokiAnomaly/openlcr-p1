/* OpenLCR-P1 compile-time configuration.
 *
 * Everything that selects a build profile lives here: firmware version,
 * build date, optional features and factory defaults.  Runtime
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
#define OPENLCR_VERSION_MAJOR    0
#define OPENLCR_VERSION_MINOR    17
#define OPENLCR_VERSION_PATCH    0
#define OPENLCR_VERSION_STR_(x)  #x
#define OPENLCR_VERSION_STR(x)   OPENLCR_VERSION_STR_(x)
#define OPENLCR_VERSION          OPENLCR_VERSION_STR(OPENLCR_VERSION_MAJOR) "." \
                                 OPENLCR_VERSION_STR(OPENLCR_VERSION_MINOR) "." \
                                 OPENLCR_VERSION_STR(OPENLCR_VERSION_PATCH)
#define OPENLCR_VERSION_STRING   "OpenLCR v" OPENLCR_VERSION
/* Compile date shown on the About page.  Uses the compiler's __DATE__ by
 * default; release tests can pin it with -DOPENLCR_BUILD_DATE="..." to
 * reproduce a reviewed artifact byte-for-byte. */
#ifndef OPENLCR_BUILD_DATE
#define OPENLCR_BUILD_DATE       __DATE__
#endif

/* --------------------------------------------------------------------------
 * Optional features
 * -------------------------------------------------------------------------- */

/* Explicit PC-link companion mode (Tools -> PC Mode).  This brings up the
 * USART1 RX/TX transport and the compact binary protocol; it never runs in
 * standalone mode.  On by default. */
#ifndef OPENLCR_FEATURE_PC_LINK
#define OPENLCR_FEATURE_PC_LINK 1
#endif

/* Stock USART1 "Check Pin" diagnostic chatter.  Off by default: normal-mode
 * serial carries no protocol and the link is reserved for PC Mode.  Enabling
 * this compiles the stock diagnostic text and USART1 bring-up. */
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

/* --------------------------------------------------------------------------
 * Factory defaults for runtime settings (config/defaults for flash record)
 * -------------------------------------------------------------------------- */
#define OPENLCR_DEFAULT_BUZZER_ON       1
#define OPENLCR_DEFAULT_AUTO_OFF_MS     60000UL

/* Timing / power constants used by the application loop. */
#define OPENLCR_LOW_BATTERY_SECONDS     5U
#define OPENLCR_TICK_MS                 5U

#endif /* OPENLCR_C_CONFIG_H */
