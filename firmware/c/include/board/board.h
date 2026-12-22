/* Core board, SysTick, IRQ mask, and USART1 TX/RX helpers. */
#ifndef OPENLCR_C_BOARD_H
#define OPENLCR_C_BOARD_H

#include "regs.h"

void lcr_init(void);
void board_irq_disable(void);
void board_irq_enable(void);
void board_timers_init(void);
uint32_t board_tick_5ms(void);
void lcr_beep_schedule(uint16_t on_ms);
/* Direct buzzer tone control for manual modes (disables scheduled beeps). */
void lcr_buzzer_hold(bool on);
void irq20_tim6_handler(void);
void irq28_usart1_handler(void);
void lcr_delay_ms(uint32_t ms);
void lcr_delay_us(uint32_t us);
void lcr_power_off(void);

void lcr_uart_init(uint32_t baud);
void lcr_uart_shutdown(void);
void lcr_uart_putc(char c);
void lcr_uart_puts(const char *s);
/* Non-blocking RX: returns 0..255, or -1 when no byte is waiting. */
int16_t lcr_uart_getc(void);

#endif /* OPENLCR_C_BOARD_H */
