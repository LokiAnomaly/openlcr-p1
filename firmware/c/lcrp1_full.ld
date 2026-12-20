/* OpenLCR-P1 experimental full-flash C firmware linker script.
 * Application starts at 0x08001800 and owns the entire flash window through
 * 0x08010000, including 0x0800FC00-0x08010000.  This target disables the
 * safe-page persistent storage and must not be used for the standard build.
 * The proven SRAM window ends at 0x200018C8 (downward-growing stack).
 */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(reset_handler)

MEMORY
{
    FLASH (rx) : ORIGIN = 0x08001800, LENGTH = 0x0000E800
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 0x000018C8
}

SECTIONS
{
    .vectors : ALIGN(4)
    {
        KEEP(*(.vectors))
    } > FLASH

    .text : ALIGN(4)
    {
        *(.text*)
        *(.rodata*)
        *(.glue_7)
        *(.glue_7t)
        *(.v4_bx)
    } > FLASH

    .data : ALIGN(4)
    {
        __data_start = .;
        *(.data*)
        __data_end = .;
    } > RAM AT > FLASH
    __data_load = LOADADDR(.data);
    /* The raw binary image built by firmware/build.py cannot represent a separate
     * RAM VMA .data segment; all writable statics must be zero-initialized
     * (they live in .bss and are cleared by startup). */
    ASSERT(__data_end == __data_start,
           "initialized .data is not supported; use zero-initialized .bss")

    .bss (NOLOAD) : ALIGN(4)
    {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        __bss_end = .;
    } > RAM

    ASSERT(__bss_end <= 0x200018C8, "SRAM exceeds proven MSP top")

    /DISCARD/ :
    {
        *(.ARM.exidx*)
        *(.ARM.extab*)
        *(.comment*)
        *(.note*)
    }
}
