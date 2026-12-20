# MCU identification

**High confidence** that this application targets the NSING N32G032
peripheral and interrupt profile. **Probable** that the assembled unit has an
N32G032 64 KiB part. The package, ordering code, silicon revision and physical
SRAM size are **unknown**. This assessment applies to the supplied firmware
and still needs confirmation for the owner's board revision.

| Firmware evidence | Reference comparison | Confidence |
| --- | --- | --- |
| Core exceptions at Cortex-M vector offsets, 32 external slots, code reached from reset decodes as ARMv6-M Thumb. | Cortex-M0 architecture as advertised for N32G03x. Core behavior alone permits other Cortex-M implementations. | Confirmed ARMv6-M-compatible application, high confidence Cortex-M0 target |
| Reset `0x08008178` uses RCC CTRL/CFG masks `0x21FF0000`, `0xFEF6FFFF`, `0xFFFBFFFF`, `0xFE00FFFF` and writes `0x3800` to RCC+0x2C plus `0x00BF0000` to RCC+0x08. It enables flash prefetch before a PLL routine. | Values and ordering match the vendor-origin `SystemInit` in the N32G032 SDK. Initial software core clock at `0x200006E8` is 48,000,000. | High confidence |
| ADC at `0x40020800` uses +0x00 status mask 2, +0x08 conversion control and +0x50 results. SPI1 at `0x40012000` polls +0x08 bit 1 and transmits at +0x0C. | User manual bus map, ADC and SPI register blocks agree. | High confidence |
| RCC `0x40021000` and FLASH `0x40022000`. FLASH uses keys via +0x04, +0x10 controls, +0x14 erase address and word-sized programming. Application page staging is 512 B. | NSING Flash geometry and register sequence agree. STM32F1 overlaps key/address values, but typical F1 programming and ADC/SPI mappings differ. | High confidence |
| EXTI `0x40010400`, AFIO `0x40010000`, GPIOA/B/C/D/F at `0x40010800/10C00/11000/11400/11C00`. GPIO reads +0x10 and uses set/reset at +0x18/+0x28. | N32G032 GPIO configuration model and offsets agree. STM32F1's GPIO input offset is +0x08. | High confidence |
| TIM3/4 at `0x40000400/00800` and TIM6 at `0x40001000` match live IRQ16, IRQ17 and IRQ20. IRQ8 samples EXTI11, and IRQ31 handles comparator-related EXTI18. | The corresponding vector ordering appears in N32G032 manual and the vendor-origin EWARM startup. DMA IRQ11 is a stub. | High confidence |
| USART1 at `0x40013800` is used directly. Configuration helper compares `0x40015000` (UART6) against its parameter to select APB2 clock. | UART6 occupies that address in N32G032. N32G031 documentation omits UART6 and TIM4 from its bus architecture. UART6 conditional logic identifies the driver family even when no UART6 is used. | High confidence for SDK family |
| `0x200018C8` startup endpoint and referenced flash near `0x0800FFD0`. | N32G032 64 KiB variants fit. N32G033's published 6 KiB SRAM terminates at `0x20001800`, below the endpoint. N32G030 and N32G031 fit the SRAM lower bound, but the verified firmware signature favors N32G032. | Probable 64 KiB part, unknown SRAM variant |

STM32F103 is a weak alternative because it uses Cortex-M3, a different
interrupt ordering, SPI1 at `0x40013000`, and ADC1 at `0x40012400`. The
N32G031 shares a number of peripheral bases and ARMv6-M, but its documented
integrated UART and timer complement provides a concrete discriminator.
N32G033 and N32G030 comparisons are at the product-family level. Also
consider a board revision with a compatible derivative until the marking
is available. [STM32 RM0008 memory map and interrupt table](https://www.st.com/resource/en/reference_manual/rm0008-stm32f101xx-stm32f102xx-stm32f103xx-stm32f105xx-and-stm32f107xx-advanced-armbased-32-bit-mcus-stmicroelectronics.pdf)
[NSING N32G03x comparison](https://www.nsingtech.com/product/general/n32g/n32g03x)
[N32G031 bus architecture](https://www.nsingtech.com/uploads/Microcontrollers/N32G031xx_V2.5.0/3-User_Manual/CN_UM_N32G031_Series_User_Manual_V2.5.0.pdf#page=26)

The strongest source comparisons are the exact RCC reset logic and the IRQ
ordering. The EWARM source labels IRQ9 TSC while the v2.5.0 manual reserves that slot. The application uses the shared default loop there. The current trace yielded no verified application call to read
the vendor UID, UCID or DBGMCU identity registers. Section 28 of the
candidate manual describes those registers and the release pack lists
device variants. The official pack archive and Keil startup source could
not be fetched in this environment. The comparison used the reference
manual, the vendor-origin system source and the EWARM startup published
in an SDK mirror. No vendor source is stored in the workspace.
[N32G032 user manual v2.5.0](https://www.nsingtech.com/uploads/Microcontrollers/N32G032xx_V2.5.0/3-User_Manual/EN_UM_N32G032_Series_User_Manual_V2.5.0.pdf)
[N32G032 DFP listing](https://www.keil.arm.com/packs/n32g032_dfp-nsing/devices/)
[N32G032 SDK SystemInit](https://github.com/NationsTechCoreLib/N32G032xx/blob/main/firmware/CMSIS/device/system_n32g032.c)
[N32G032 SDK EWARM vector source](https://github.com/NationsTechCoreLib/N32G032xx/blob/main/firmware/CMSIS/device/startup/startup_n32g032_EWARM.S)

The clearest confirmation is a legible MCU marking and board revision, then
a read-only chip identity check when electrical condition and debug access
are established. See [owner checks](hardware-pinout.md#physical-investigations).

---
