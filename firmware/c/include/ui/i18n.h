/* Compile-time localization interface.
 *
 * All user-visible text is addressed by a text_id_t and resolved through
 * i18n_text() at runtime.  A build selects exactly one language in config.h
 * (OPENLCR_LANG); the English table is the reference implementation.  Text is
 * stored as UTF-8.  The LCD layer decodes UTF-8 codepoints and asks
 * ui_font_lookup() for a glyph, so adding a language only requires a string
 * table plus the extra glyphs it needs.
 *
 * Keep translated strings within 21 cells (126 px at 6 px/cell): the host
 * test checks the English table and new languages should add the same check.
 */
#ifndef OPENLCR_C_I18N_H
#define OPENLCR_C_I18N_H

#include <stdint.h>

typedef enum {
    STR_CAL_PAGE = 0,        /* Calibration page */
    STR_CAL_DONE,            /* Calibration done */
    STR_SAVED,               /* Saved */
    STR_CAL_FAILED,          /* Calibration failed */
    STR_USING_DEFAULTS,      /* Using defaults */
    STR_CAL_RUNNING,         /* Calibrating... */
    STR_KEEP_OPEN,           /* Keep sockets open */
    STR_REMOVE_PARTS,        /* Remove all parts */
    STR_FROM_SOCKETS,        /* from sockets 1 2 3 */
    STR_KEEP_THEM_OPEN,      /* Keep them open */
    STR_MODE_SKIP,           /* MODE: Skip */

    STR_LOW_POWER,           /* Low power */
    STR_POWER_OFF_IN,        /* Power off in */

    STR_UNKNOWN,             /* Unknown/No Component */
    STR_OR_DAMAGED,          /* or damaged */
    STR_IR_DECODING,         /* Infrared Decoding */
    STR_ADDRESS_CODE,        /* Address Code */
    STR_COMMAND_CODE,        /* Command Code */
    STR_VOLTAGE_REGULATOR,   /* Voltage Regulator */
    STR_VOLTAGE_REGULATION,  /* Voltage Regulation */
    STR_DIODE,               /* Diode */
    STR_REVERSE_INSERTION,   /* +/- Reverse */
    STR_INSERTION,           /* Insertion ! */
    STR_MEASURING,           /* Measuring... */

    STR_NPN_TRANSISTOR,      /* NPN Transistor */
    STR_PNP_TRANSISTOR,      /* PNP Transistor */
    STR_JFET,                /* JFET */
    STR_MOSFET,              /* MOSFET */
    STR_IGBT,                /* IGBT */
    STR_N_CHANNEL,           /* N-channel */
    STR_P_CHANNEL,           /* P-channel */
    STR_THYRISTOR_SCR,       /* Thyristor SCR */
    STR_THYRISTOR_TRIAC,     /* Thyristor TRIAC */
    STR_DUAL_DIODE,          /* Dual Diode */
    STR_DUAL_RESISTANCE,     /* Dual Resistance */
    STR_CAPACITANCE,         /* Capacitance */
    STR_RESISTANCE,          /* Resistance */
    STR_INDUCTOR,            /* Inductor */
    STR_BATTERY,             /* Battery */

    STR_HFE,                 /* hFE: */
    STR_IE,                  /* Ie: */
    STR_UBE,                 /* Ube: */
    STR_ID,                  /* Id: */
    STR_VG,                  /* Vg: */
    STR_IDSS,                /* Idss: */
    STR_VT,                  /* Vt: */
    STR_CG,                  /* Cg: */
    STR_RDS,                 /* Rds: */
    STR_UF,                  /* Uf: */
    STR_VF,                  /* Vf: */
    STR_VF1,                 /* Vf1: */
    STR_VF2,                 /* Vf2: */
    STR_IR,                  /* Ir: */
    STR_CAP,                 /* Cap: */
    STR_VALUE,               /* value: */
    STR_L,                   /* L: */
    STR_L_VALUE,             /* L_value: */
    STR_R_VALUE,             /* R_value: */
    STR_VLOSS,               /* vloss: */
    STR_ESR,                 /* esr: */
    STR_BAT,                 /* Bat: */
    STR_VEXT,                /* Vext: */

    STR_MENU_TITLE,          /* Tools */
    STR_MENU_SENSORS,        /* Sensors */
    STR_MENU_TEST_MODE,      /* Test mode */
    STR_MENU_AVERAGING,      /* Averaging */
    STR_MENU_CONT_THRESH,    /* Continuity thresh */
    STR_MENU_BUZZER,         /* Buzzer */
    STR_MENU_AUTO_OFF,       /* Auto-off */
    STR_MENU_CALIBRATION,    /* Calibration */
    STR_MENU_DIAGNOSTICS,    /* Diagnostics */
    STR_MENU_DEFAULTS,       /* Restore defaults */
    STR_MENU_ABOUT,          /* About */
    STR_MENU_HINT,           /* TEST:OK ZENER:Next */
    STR_DETAIL_HINT,         /* TEST:OK ZENER:Back */
    STR_ON,                  /* On */
    STR_OFF,                 /* Off */
    STR_AVG_1X,              /* 1x */
    STR_AVG_2X,              /* 2x */
    STR_AVG_4X,              /* 4x */
    STR_AUTO_30S,            /* 30s */
    STR_AUTO_60S,            /* 60s */
    STR_AUTO_120S,           /* 120s */
    STR_CAL_HINT,            /* TEST:Recal ZENER:Back */
    STR_CONFIRM_RESET,       /* Reset all settings? */
    STR_HINT_NO_YES,         /* TEST:Yes ZENER:No */
    STR_DIAG_SCALE,          /* Scale: */
    STR_DIAG_T21,            /* T21: */
    STR_DIAG_T20,            /* T20: */
    STR_DIAG_T10,            /* T10: */
    STR_ABOUT_CREATED_BY,    /* Created by */
    STR_ABOUT_AUTHOR,        /* Lefteris Garyfalakis */
    STR_ABOUT_GITHUB,        /* GitHub: @lefterisgar */
    STR_ABOUT_BUILT,         /* Built: */

    STR_IR_INFO_TITLE,       /* IR Info */
    STR_IR_PROTOCOL,         /* Protocol: */
    STR_IR_BITS,             /* Bits: */
    STR_IR_FRAMES,           /* Frames: */
    STR_IR_ERRORS,           /* Errors: */
    STR_IR_LEAD,             /* Lead us: */
    STR_IR_BIT_TIMES,        /* Bit us: */
    STR_IR_NEC,              /* NEC */
    STR_IR_NO_FRAME,         /* No frame yet */
    STR_IR_NEC_REPEAT,       /* NEC Repeat */
    STR_IR_SAMSUNG,          /* Samsung */
    STR_IR_SONY12,           /* Sony 12 */
    STR_IR_SONY15,           /* Sony 15 */
    STR_IR_SONY20,           /* Sony 20 */
    STR_IR_RC5,              /* RC5 */
    STR_IR_RC6,              /* RC6 */
    STR_IR_HISTORY,          /* IR History */
    STR_IR_NEXT_HINT,        /* MODE: Next */
    STR_IR_REPEAT_SHORT,     /* REP */
    STR_IR_REPEAT_FRAME,     /* Repeat frame */
    STR_IR_DECODE_FAILED,    /* Decode failed */

    STR_TEST_CONT,           /* Cont */
    STR_TEST_LIVER,          /* Live R */
    STR_TEST_DHT,            /* DHT */
    STR_TEST_DHT11,          /* DHT11 */
    STR_TEST_DHT22,          /* DHT22 */
    STR_CONT_5,              /* 5 OHM */
    STR_CONT_10,             /* 10 OHM */
    STR_CONT_50,             /* 50 OHM */
    STR_CONT_100,            /* 100 OHM */
    STR_MANUAL_HOLD,         /* HOLD */
    STR_MANUAL_LIVE,         /* LIVE */
    STR_MANUAL_HINT,         /* TEST: Hold/Resume */
    STR_MANUAL_R,            /* R: */
    STR_MANUAL_OPEN,         /* OPEN */
    STR_MANUAL_CONT_OK,      /* CONTINUITY */
    STR_MANUAL_THRESH,       /* Thresh: */
    STR_MANUAL_TOTAL,        /* Total: */
    STR_MANUAL_POS,          /* Pos: */
    STR_DHT_HUMIDITY,        /* Humidity: */
    STR_DHT_TEMP,            /* Temp: */
    STR_DHT_DETECTING,       /* Detecting pinout... */
    STR_DHT_RECHECK_HINT,    /* TEST: Recheck */
    STR_POT_TITLE,           /* Potentiometer */
    STR_POT_INFO,            /* Pot Info */
    STR_OPEN_HINT,           /* TEST:Open ZENER:Next */
    STR_POT_TRACK_LABEL,     /* Track: */
    STR_POT_SPAN_LABEL,      /* Span: */
    STR_POT_WEAR,            /* WEAR */
    STR_POT_WIPER,           /* WIPER */
    STR_POT_TURN,            /* Turn wiper */
    STR_POT_ERR,             /* Err: */
    STR_POT_MIS,             /* Mis: */
    STR_STATUS_OK,           /* OK */
    STR_STATUS_ERR,          /* ERR */
    STR_DHT_INFO_TITLE,      /* DHT Info */
    STR_DHT_TYPE_LABEL,      /* Type: */
    STR_DHT_PINS_LABEL,      /* Pins: */
    STR_DHT_RAW_LABEL,       /* Raw: */
    STR_DHT_CHECK_LABEL,     /* Check: */
    STR_DHT_LAST_LABEL,      /* Last: */
    STR_DHT_FRAMES_ERR,      /* Frames/Err: */
    STR_DHT_BAD_DATA,        /* Bad data */
    STR_ZENER_BACK_HINT,     /* ZENER:Back */
    STR_HOLD_INFO_HINT,      /* TEST:Hold ZENER:Info */
    STR_DHT_NO_RESP,         /* No response */
    STR_DHT_CHECKSUM,        /* Checksum err */

    STR_COUNT
} text_id_t;

#define LCR_TR(id) i18n_text(id)

/* Establish a known fallback if the selected language lacks an entry. */
const char *i18n_text(text_id_t id);

/* Decode one UTF-8 codepoint and advance *cursor.  Invalid sequences yield
 * U+FFFD and advance by one byte so rendering always terminates. */
uint32_t i18n_utf8_next(const char **cursor);

/* Number of display cells (codepoints) in a UTF-8 string, saturated at 255. */
uint8_t i18n_text_cells(const char *text);

#endif /* OPENLCR_C_I18N_H */
