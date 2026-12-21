/* Stock-compatible component measurement engine and result state. */
#ifndef OPENLCR_C_MEASURE_H
#define OPENLCR_C_MEASURE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    CLS_NONE = 0,
    CLS_RL = 1,
    CLS_IDENT_1 = 2,
    CLS_DIODE = 3,
    CLS_BJT = 4,
    CLS_FET = 5,
    CLS_SCR = 6,
    CLS_TRIAC = 7,
    CLS_CAP = 8,
    CLS_IDENT_2 = 10,
    CLS_FALLBACK = 11,
    CLS_ZENER = 15,
} component_class_t;

/* Result form selected after classification.  Acquisition fills this so the
 * LCD renderer and a future PC-link serializer can share one decision instead
 * of repeating class/count/flag logic. */
typedef enum {
    DISPATCH_UNKNOWN = 0,       /* identification/fallback screen */
    DISPATCH_MEASURING,         /* identification in progress */
    DISPATCH_INDUCTOR,
    DISPATCH_RESISTANCE,
    DISPATCH_DUAL_RESISTANCE,
    DISPATCH_DIODE,
    DISPATCH_DUAL_DIODE,
    DISPATCH_NPN,
    DISPATCH_PNP,
    DISPATCH_JFET_N,
    DISPATCH_JFET_P,
    DISPATCH_MOSFET_N,
    DISPATCH_MOSFET_P,
    DISPATCH_IGBT_N,
    DISPATCH_IGBT_P,
    DISPATCH_SCR,
    DISPATCH_TRIAC,
    DISPATCH_CAPACITOR,
    DISPATCH_ZENER,
} dispatch_kind_t;

/* Stock RAM state used by acquisition/classification stages. */
typedef struct {
    /* 0x20000010.. */
    uint8_t acq_state;       /* 0x20000010 */

    /* 0x200006D8 Zener mode state (kept separate from result structs) */
    uint8_t zener_flags;     /* bit0 enabled, bit1 range flag */
    uint16_t zener_value;    /* Zener reading x10 (mV units) */

    /* 0x20000018 timing/capacitance struct */
    volatile uint8_t timing_flags; /* +0; touched by comparator/TIM3 IRQs */
    uint8_t loss_percent;    /* +1 */
    uint16_t esr_centiohm;   /* +2 */
    uint32_t timing_role_r0; /* +4 */
    uint32_t timing_role_r1; /* +8 */
    uint8_t timing_exponent; /* +12, signed byte */
    uint32_t cg_value;       /* +16 */
    volatile uint32_t timing_capture; /* +20 (low u16 captured; IRQ writes) */
    volatile uint16_t timing_timeout; /* +22; incremented by TIM3 IRQ */

    /* 0x20000030.. */
    uint8_t scan_stage;      /* 0x20000030 */
    uint8_t class_id;        /* 0x20000032 */
    uint8_t prev_class;      /* 0x20000033 */
    uint16_t flags;          /* 0x20000034 */
    uint16_t prev_flags;     /* 0x20000036 */
    uint8_t sample_count;    /* 0x2000003A + 6 (default 10) */

    /* 0x20000048 accumulator */
    uint8_t acc_update;      /* +0 */
    uint32_t ratio754;       /* +4 */
    uint32_t ratio8;         /* +8 */
    uint32_t ratio12;        /* +12 */
    uint32_t max754;         /* +16 */
    uint32_t max770;         /* +20 */

    /* 0x2000070C diode candidates */
    uint8_t diode_count;
    uint16_t diode_role9[6];
    uint16_t diode_role8[6];
    uint16_t diode_value[6];

    /* 28-byte result structs 754 (N-side/misc) and 770 (P-side/misc) */
    uint32_t res754[6];      /* +0,+4,+8,+12,+16,+20 */
    uint32_t res770[6];
    uint8_t roles754[3];     /* +24,+25,+26 */
    uint8_t roles770[3];
    uint8_t counter754;      /* +27 */

    /* 0x20000734 resistance/inductance results */
    uint16_t rl_count;
    uint32_t rl_value[3];    /* +4+4n */
    uint8_t rl_role_r0[3];   /* +0x10+n */
    uint8_t rl_role_r1[3];   /* +0x13+n */
    uint8_t rl_flag[3];      /* +0x16+n */
    uint8_t rl_pin_cur;      /* +0x19 */
    uint8_t rl_pin_prev;     /* +0x1A */

    /* 0x2000078C scratch words; SCR(byte_offset) accesses this */
    uint16_t scratch[17];    /* offsets 0x00..0x20 */

    /* 0x200007B0 inductance timing candidate */
    volatile uint8_t ind_flags; /* +0; cleared by comparator IRQ */
    uint32_t ind_value;      /* +4 */
    volatile uint16_t ind_timeout; /* +14 (u16); incremented by TIM3 IRQ */
    volatile uint16_t ind_capture; /* +12 (u16); written by comparator IRQ */

    /* Post-classification dispatch result.  dispatch_arg0/1 carry extra
     * acquire output that the renderer would otherwise have to recompute
     * (currently diode Ir and capacitance). */
    uint8_t dispatch_kind;
    uint16_t dispatch_arg0;
    uint16_t dispatch_arg1;
} measure_state_t;

extern measure_state_t g_measure;

#define SCR(byte_offset) (g_measure.scratch[(byte_offset) / 2U])

void measure_reset_scan_results(void);
void measure_reset_all_results(void);

void component_scan_pair(uint8_t r0, uint8_t r1, uint8_t r2);
void measurement_pair_timing(uint8_t r0, uint8_t r1, uint8_t r2);
void probe_timing_ramp_candidate(uint8_t r0, uint8_t r1);
void probe_timing_acquisition_candidate(uint8_t r0, uint8_t r1);
void probe_classification_path_a(void);
void probe_ratio_classification_stage(void);
void probe_classification_path_b(void);
void rl_candidate_acquisition(void);
void measure_component_scan(void);

/* Fast, bounded, cooperative-TEST-polls resistance measurement for one
 * socket role pair (r0,r1; r2 is the unused third role).  Returns true and
 * value/flag in the same encoding as rl_value/rl_flag. */
bool measure_manual_resistance(uint8_t r0, uint8_t r1, uint8_t r2,
                               uint32_t *value, uint8_t *flag);

#endif /* OPENLCR_C_MEASURE_H */
