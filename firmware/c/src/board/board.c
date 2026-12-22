/* Core board bring-up, SysTick helpers, TIM6/TIM8 timers, USART1 TX/RX, and
 * safe power-off. */
#include "board.h"
#include "lcd.h"
#include "math.h"
#include "config.h"
#include "regs.h"

/* TIM6 5 ms tick counter and PB8/TIM8_CH1 one-shot beep state. */
static volatile uint32_t g_tick5ms;
static volatile uint16_t g_beep_on_ms;
static volatile uint16_t g_beep_elapsed_ms;
static volatile uint8_t g_beep_active;
#if OPENLCR_FEATURE_PC_LINK
#define UART_RX_RING_SIZE 128U
static volatile uint8_t g_uart_rx_ring[UART_RX_RING_SIZE];
static volatile uint8_t g_uart_rx_head;
static volatile uint8_t g_uart_rx_tail;
#endif

/* Stock 0x08002634/0x080027b0/0x08006178 timer bring-up. */
void board_timers_init(void)
{
    RCC_APB1ENR |= RCC_APB1_TIM6;
    RCC_APB2ENR |= RCC_APB2_TIM8;

    /* PB8 AF5 (TIM8_CH1).  Keep CC1E off so the pin is silent until a
     * scheduled beep starts. */
    GPIOB_MODER = (GPIOB_MODER & ~(3UL << 16)) | (2UL << 16);
    GPIOB_OTYPER &= ~(1UL << 8);
    GPIOB_PUPDR &= ~(3UL << 16);
    /* PB8 is in the high alternate-function register (pins 8..15); AF5 is
     * TIM8_CH1.  The previous AFRL write configured PB0 instead, so TIM8
     * never reached the buzzer pin. */
    GPIOB_AFRH = (GPIOB_AFRH & ~0x0000000fUL) | 0x00000005UL;

    /* TIM8: 48 MHz / 48 = 1 MHz; ARR=369 -> 2702.7 Hz like stock
     * (1,000,000/2,700 integer path).  CH1 PWM mode 1, 50 % compare. */
    TIM8_CR1 = 0;
    TIM8_PSC = 47;
    TIM8_ARR = 369;
    TIM8_CCMR1 = (TIM8_CCMR1 & ~0x000000ffUL) | 0x00000068UL;
    TIM8_CCR1 = 185;
    TIM8_CCER &= ~0x00000001UL;
    TIM8_EGR = 1;
    TIM8_SR &= ~1UL;
    /* Advanced timer: set MOE (BDTR bit15) so CH1 can reach PB8, and match
     * stock CR1 ARPE+CEN.  Without MOE the timer output stays inactive. */
    TIM8_BDTR |= 0x8000UL;
    TIM8_CR1 = 0x00000081UL;

    /* TIM6: 5 ms periodic update interrupt (1 MHz / 5000). */
    TIM6_CR1 = 0;
    TIM6_PSC = 47;
    TIM6_ARR = 4999;
    TIM6_EGR = 1;
    TIM6_SR &= ~1UL;
    TIM6_DIER = 1;

    /* NVIC IRQ20 (TIM6) priority 0, enable. */
    uint32_t addr = NVIC_IPR_BASE + (20UL / 4UL) * 4UL;
    uint32_t value = REG32(addr);
    uint32_t shift = (20UL % 4UL) * 8UL;
    value = (value & ~(0xffUL << shift)) | (0x00UL << shift);
    REG32(addr) = value;
    REG32(NVIC_ISER_BASE) = NVIC_IRQ20_MASK;

    g_tick5ms = 0;
    TIM6_CR1 = 1;
}

static void buzzer_output(bool on)
{
    if (on) {
        TIM8_CCER |= 1UL;
    } else {
        TIM8_CCER &= ~1UL;
    }
}

void lcr_buzzer_hold(bool on)
{
    g_beep_active = 0U;
    buzzer_output(on);
}

/* Stock buzzer_schedule wrapper: one-shot PB8 pulse of on_ms. */
void lcr_beep_schedule(uint16_t on_ms)
{
    if (on_ms < 10U) {
        on_ms = 10U;
    }
    g_beep_on_ms = on_ms;
    g_beep_elapsed_ms = 0;
    g_beep_active = 1U;
}

/* Stock 0x08002858 one-shot scheduler, 5 ms per TIM6 tick. */
static void buzzer_tick_5ms(void)
{
    if (g_beep_active == 0U) {
        return;
    }
    uint16_t elapsed = (uint16_t)(g_beep_elapsed_ms + 5U);
    g_beep_elapsed_ms = elapsed;
    if (elapsed <= g_beep_on_ms) {
        buzzer_output(true);
    } else {
        buzzer_output(false);
        g_beep_active = 0U;
    }
}

uint32_t board_tick_5ms(void)
{
    return g_tick5ms;
}

void irq20_tim6_handler(void)
{
    if ((TIM6_SR & 1UL) == 0UL) {
        return;
    }
    if ((TIM6_DIER & 1UL) == 0UL) {
        return;
    }
    TIM6_SR &= ~1UL;
    g_tick5ms++;
    buzzer_tick_5ms();
}

void board_irq_disable(void)
{
    __asm__ volatile("cpsid i" ::: "memory");
}

void board_irq_enable(void)
{
    __asm__ volatile("cpsie i" ::: "memory");
}

/* Stock system_init (0x08008178) + configure_system_clock (0x08007d68).
 * Brings the N32G032 up from internal 8 MHz HSI to the stock 48 MHz PLL
 * configuration, matching flash wait bits and bus prescalers.  This is
 * required for stock timed-capture counts, TIM3/TIM4/TIM6 tick rates and
 * UART/SysTick divisors. */
static void board_clock_init(void)
{
    RCC_CTRL |= 1UL;
    RCC_CFG &= 0x21ff0000UL;
    RCC_CTRL &= 0xfef6ffffUL;
    RCC_CTRL &= ~(1UL << 18);
    RCC_CFG &= 0xfe00ffffUL;
    REG32(LCR_RCC_BASE + 0x2cUL) = 0x3800UL; /* stock RCC+0x2c = 7<<11 */
    RCC_EVENT_CFG = 0x00bf0000UL;
    FLASH_ACR |= 16UL;

    /* configure_system_clock: enable HSI, wait ready (bounded). */
    RCC_CTRL |= 1UL;
    uint32_t spin = 0UL;
    while ((RCC_CTRL & 2UL) == 0UL) {
        if (++spin >= 0x500UL) {
            return; /* leave the safe reset clock rather than hang */
        }
    }

    FLASH_ACR &= ~3UL;
    FLASH_ACR |= 2UL;

    (void)RCC_CFG;
    RCC_CFG &= ~(3UL << 22);
    RCC_CFG &= 0xfec0ffffUL;
    RCC_CFG |= (3UL << 16);
    RCC_CTRL |= (1UL << 24); /* PLLON */
    spin = 0UL;
    while ((RCC_CTRL & (1UL << 25)) == 0UL) {
        if (++spin >= 0x100000UL) {
            return;
        }
    }
    RCC_CFG &= ~3UL;
    RCC_CFG |= 2UL;
    spin = 0UL;
    while ((RCC_CFG & 0xc008UL) != 0x4000UL) {
        if (++spin >= 0x100000UL) {
            return;
        }
    }

    /* sub_08006ccc(0) and sub_08006ce0(0): clear bus prescalers. */
    RCC_CFG &= ~0xf0UL;
    RCC_CFG &= ~(7UL << 11);
}

void lcr_init(void)
{
    /* Blank the backlight as early as possible.  A warm boot after flashing
     * can inherit PB9 lit from the bootloader (or leave it floating on cold
     * boot); keeping it low through panel reset/init/clear hides all GRAM and
     * init transients that otherwise show as a boot flicker. */
    RCC_APB2ENR |= RCC_APB2_GPIOB;
    lcr_lcd_backlight(false);

    /* Drive PB3 low as early as possible so the measurement relay/frontend
     * is released immediately after the bootloader (no floating interval). */
    GPIOB_BRR = (1UL << 3);
    GPIOB_OTYPER &= ~(1UL << 3);
    GPIOB_MODER = (GPIOB_MODER & ~(3UL << 6)) | (1UL << 6);

    board_clock_init();

    RCC_APB2ENR |= RCC_APB2_MASK;
    board_timers_init();

    /* Latch power (PA8 high) and configure PA8 as output.  PA9/PA10 stay as
     * reset inputs until lcr_uart_init() is called (PC Mode entry, or boot
     * only when SERIAL_DIAG is explicitly enabled). */
    GPIOA_BSRR = LCR_PWR_LATCH_PIN;
    GPIOA_MODER = (GPIOA_MODER & ~0x000f0000UL) | 0x00010000UL;

    /* Keep Zener boost enable (PF6) explicitly driven LOW and output. */
    GPIOF_BRR = LCR_ZENER_EN_PIN;
    GPIOF_OTYPER &= ~LCR_ZENER_EN_PIN;
    GPIOF_MODER = (GPIOF_MODER & ~LCR_PF6_MODE_MASK) | LCR_PF6_MODE_OUT;

#if OPENLCR_FEATURE_SERIAL_DIAG
    lcr_uart_init(LCR_UART_BAUD);
#endif

    /* 1 ms SysTick for LCD init delays; inputs_init switches this to 20 ms. */
    SYSTICK_CTRL = 0;
    SYSTICK_LOAD = TICK_RELOAD_1MS;
    SYSTICK_VAL = 0;
    (void)SYSTICK_CTRL;
    SYSTICK_CTRL = 5; /* ENABLE | CLKSOURCE, no interrupt */
}

/* SysTick uses the external reference HCLK/8 = 6 MHz at the stock 48 MHz
 * core clock.  This matches stock 0x0800A150/0x0800A178/0x0800A1EC units:
 * one tick is 1/6 us, 6000 ticks are 1 ms.  Chunk at 1 ms so the 24-bit
 * reload is never exceeded and every delay is exact. */
static void systick_wait_ticks(uint32_t ticks)
{
    if (ticks == 0UL) {
        return;
    }
    if (ticks > 0x00ffffffUL) {
        ticks = 0x00ffffffUL;
    }
    SYSTICK_CTRL = 0;
    SYSTICK_LOAD = ticks - 1UL;
    SYSTICK_VAL = 0;
    (void)SYSTICK_CTRL;
    SYSTICK_CTRL = 1; /* ENABLE, CLKSOURCE=external HCLK/8 */
    while ((SYSTICK_CTRL & SYSTICK_COUNTFLAG) == 0UL) {
    }
    SYSTICK_CTRL = 0;
}

void lcr_delay_us(uint32_t us)
{
    /* Split before multiplying so us*6 can never wrap 32 bits. */
    while (us > 2500UL) {
        systick_wait_ticks(2500UL * SYSTICK_TICKS_PER_US);
        us -= 2500UL;
    }
    if (us != 0UL) {
        systick_wait_ticks(us * SYSTICK_TICKS_PER_US);
    }
}

void lcr_delay_ms(uint32_t ms)
{
    while (ms > 250UL) {
        systick_wait_ticks(250UL * SYSTICK_TICKS_PER_MS);
        ms -= 250UL;
    }
    if (ms != 0UL) {
        systick_wait_ticks(ms * SYSTICK_TICKS_PER_MS);
    }
}

#if OPENLCR_FEATURE_SERIAL_DIAG || OPENLCR_FEATURE_PC_LINK
void lcr_uart_init(uint32_t baud)
{
    RCC_APB2ENR |= RCC_APB2_GPIOA | RCC_APB2_USART1;
    /* PA9 is USART1 TX (AF4). */
    GPIOA_AFRH = (GPIOA_AFRH & ~0xf0UL) | 0x40UL;
    GPIOA_MODER = (GPIOA_MODER & ~LCR_PA8_PA9_MODES) | LCR_PA8_OUT_PA9_AF;
#if OPENLCR_FEATURE_PC_LINK
    /* PA10 is USART1 RX (AF4) with a pull-up, matching the verified echo
     * build.  Re-applying the pin mux on every init makes PC Mode robust
     * after probe/manual activity. */
    GPIOA_AFRH = (GPIOA_AFRH & ~0x00000f00UL) | 0x00000400UL;
    GPIOA_MODER = (GPIOA_MODER & ~LCR_PA10_MODE_MASK) | LCR_PA10_AF;
    GPIOA_PUPDR = (GPIOA_PUPDR & ~LCR_PA10_PULL_MASK) | LCR_PA10_PULLUP;
#endif
    if (baud == 0UL) {
        baud = LCR_UART_BAUD;
    }
#if OPENLCR_FEATURE_PC_LINK
    g_uart_rx_head = 0U;
    g_uart_rx_tail = 0U;
#endif
    /* Stock configure_uart (0x08008e98): USARTDIV = fck/(16*baud), scaled
     * by 100, split into 12-bit mantissa and 4-bit rounded fraction.  At
     * the stock 48 MHz APB2 clock and 115200 baud this yields BRR = 417. */
    uint32_t scaled = udiv32((LCR_STOCK_SYSCLK_HZ * 25UL), baud * 4UL);
    uint32_t whole = udiv32(scaled, 100UL);
    uint32_t frac = urem32(scaled, 100UL);
    uint32_t frac_brr = urem32(udiv32((frac << 4) + 50UL, 100UL), 16UL);
    uint16_t brr = (uint16_t)(((whole << 4) & 0x0fffUL) | frac_brr);

    REG16(LCR_USART1_BASE + 0x0CUL) = 0;
    REG16(LCR_USART1_BASE + 0x10UL) = 0;
    REG16(LCR_USART1_BASE + 0x14UL) = 0;
    REG16(LCR_USART1_BASE + 0x08UL) = brr;
#if OPENLCR_FEATURE_PC_LINK
    REG16(LCR_USART1_BASE + 0x0CUL) = 0x202c; /* UE | TE | RE | RXNEIE */
    /* IRQ28 (USART1/2): priority 2, enabled so a 115200-baud burst is
     * captured into the RX ring even while the 5 ms main loop is busy.
     * Preserve the shared priority word containing IRQ29..31. */
    uint32_t ipr = REG32(NVIC_IPR_BASE + 28UL);
    ipr = (ipr & ~0x000000ffUL) | 0x00000080UL;
    REG32(NVIC_IPR_BASE + 28UL) = ipr;
    REG32(NVIC_ISER_BASE) = (1UL << 28);
#else
    REG16(LCR_USART1_BASE + 0x0CUL) = 0x2008; /* UE | TE */
#endif
}

#if OPENLCR_FEATURE_PC_LINK
void lcr_uart_shutdown(void)
{
    /* Let the final response byte leave the shift register before disabling
     * USART1, then release the IRQ and return PA9/PA10 to reset inputs. */
    for (uint32_t n = 0UL; n < 100000UL; ++n) {
        if ((USART1_STS & USART_TC) != 0UL) {
            break;
        }
    }
    REG16(LCR_USART1_BASE + 0x0CUL) = 0U;
    REG32(NVIC_ICER_BASE) = (1UL << 28);
    g_uart_rx_head = 0U;
    g_uart_rx_tail = 0U;
    GPIOA_AFRH &= ~((0x0fUL << 4) | (0x0fUL << 8));
    GPIOA_MODER &= ~((3UL << 18) | (3UL << 20));
    GPIOA_PUPDR &= ~LCR_PA10_PULL_MASK;
    RCC_APB2ENR &= ~RCC_APB2_USART1;
}
#endif

void lcr_uart_putc(char c)
{
    /* Wait far longer than one 115200-baud character time before giving up,
     * so a burst of diagnostic text cannot be silently truncated. */
    for (uint32_t n = 0; n < 100000UL; ++n) {
        if ((USART1_STS & USART_TXDE) != 0UL) {
            REG16(LCR_USART1_BASE + 0x04UL) = (uint16_t)(uint8_t)c;
            return;
        }
    }
}

void lcr_uart_puts(const char *s)
{
    while (*s != '\0') {
        lcr_uart_putc(*s++);
    }
}

#if OPENLCR_FEATURE_PC_LINK
void irq28_usart1_handler(void)
{
    uint32_t sts = USART1_STS;
    if ((sts & USART_RXNE) != 0UL) {
        uint8_t c = (uint8_t)(REG16(LCR_USART1_BASE + 0x04UL) & 0xffUL);
        uint8_t next = (uint8_t)((g_uart_rx_head + 1U)
                                 & (UART_RX_RING_SIZE - 1U));
        if (next != g_uart_rx_tail) {
            g_uart_rx_ring[g_uart_rx_head] = c;
            g_uart_rx_head = next;
        }
        return;
    }
    if ((sts & USART_RX_ERRORS) != 0UL) {
        /* Reading SR then DR clears overrun/framing/noise flags. */
        (void)REG16(LCR_USART1_BASE + 0x04UL);
    }
}

int16_t lcr_uart_getc(void)
{
    if (g_uart_rx_tail == g_uart_rx_head) {
        return -1;
    }
    uint8_t c = g_uart_rx_ring[g_uart_rx_tail];
    g_uart_rx_tail = (uint8_t)((g_uart_rx_tail + 1U)
                               & (UART_RX_RING_SIZE - 1U));
    return (int16_t)c;
}
#endif
#endif

void lcr_power_off(void)
{
    board_irq_disable();
    /* Backlight off, display off, PF6 low, then release PA8 latch. */
    GPIOB_BRR = LCR_LCD_BL_PIN;
    lcd_display_off();
    GPIOF_BRR = LCR_ZENER_EN_PIN;
    GPIOA_BRR = LCR_PWR_LATCH_PIN;
    for (;;) {
    }
}
