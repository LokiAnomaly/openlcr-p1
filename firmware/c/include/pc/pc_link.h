/* Compact binary PC-link v1 command handlers (explicit PC Mode only). */
#ifndef OPENLCR_C_PC_LINK_H
#define OPENLCR_C_PC_LINK_H

#include <stdint.h>

#define PC_STATUS_OK                  0x00U
#define PC_STATUS_BAD_PAYLOAD         0x01U
#define PC_STATUS_UNSUPPORTED_CMD     0x02U
#define PC_STATUS_BAD_ARG             0x03U
#define PC_STATUS_BAD_STATE           0x04U
#define PC_STATUS_BUSY                0x05U
#define PC_STATUS_NO_DATA             0x06U
#define PC_STATUS_VERSION_UNSUPPORTED 0x07U
#define PC_STATUS_IO_ERROR            0x08U
#define PC_STATUS_INTERNAL            0x0FU

#define PC_FUNCTION_NONE      0U
#define PC_FUNCTION_COMPONENT 1U
#define PC_FUNCTION_ZENER     2U
#define PC_FUNCTION_CONTINUITY 3U
#define PC_FUNCTION_LIVE_R    4U
#define PC_FUNCTION_POT       5U
#define PC_FUNCTION_DHT       6U
#define PC_FUNCTION_IR        7U

typedef struct {
    uint8_t app_state;
    uint8_t function;
    uint8_t busy;
    uint32_t uptime_ms;
} pc_link_status_t;

/* Application callbacks into the standalone state machine.  pc_link_begin()
 * must receive a complete table; callbacks are assumed non-null. */
typedef struct {
    /* Stop prior activity, start the requested function, and for
     * COMPONENT/ZENER run the one-shot acquisition and latch its result.
     * Returns a PC_STATUS_* value. */
    uint8_t (*function_start)(uint8_t function);
    /* Stop all function activity, keeping any latched result. */
    uint8_t (*function_stop)(void);
    uint8_t (*get_function)(void);
    uint8_t (*get_busy)(void);
    void (*get_status)(pc_link_status_t *out);
} pc_link_ops_t;

void pc_link_begin(const pc_link_ops_t *ops);
/* Process pending RX bytes; returns 1 after SESSION_END was acknowledged. */
uint8_t pc_link_service(void);
void pc_link_end(void);

/* Serialize the acquired g_measure state as the latched compact result,
 * incrementing result_seq.  Called by the application after a completed
 * COMPONENT/ZENER acquisition. */
void pc_link_latch_result(void);

#endif /* OPENLCR_C_PC_LINK_H */
