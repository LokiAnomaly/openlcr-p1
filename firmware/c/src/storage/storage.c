/* Safe-page flash persistence for the calibration record and settings.
 *
 * The stock updater overwrites the safe page on every flash, so a freshly
 * flashed image starts uncalibrated and asks once for open-socket calibration.
 * Protected 0x0800FE00-0x08010000 is outside the linker FLASH region and is
 * additionally excluded by the static assertion and runtime check below.
 */
#include "storage.h"

#include "calibration.h"
#include "config.h"
#include "regs.h"
#include "settings.h"

#if OPENLCR_FULL_FLASH
/* The experimental full-flash image may occupy 0x0800FC00-0x08010000, so
 * persistent calibration/settings records cannot be read or written there.
 * Keep settings in RAM only and compile out all flash erase/program code. */
bool storage_load_settings(void)
{
    return false;
}

bool storage_save_all(void)
{
    return false;
}
#else
#define FLASH_CTRL_BASE 0x40022000UL
#define FLASH_KEY_REG   REG32(FLASH_CTRL_BASE + 0x04UL)
#define FLASH_SR_REG    REG32(FLASH_CTRL_BASE + 0x0CUL)
#define FLASH_CR_REG    REG32(FLASH_CTRL_BASE + 0x10UL)
#define FLASH_AR_REG    REG32(FLASH_CTRL_BASE + 0x14UL)

#define FLASH_KEY1 0x45670123UL
#define FLASH_KEY2 0xCDEF89ABUL
#define FLASH_SR_CLEAR_FLAGS 0x34UL
#define FLASH_CR_PG   0x0001UL
#define FLASH_CR_PER  0x0002UL
#define FLASH_CR_STRT 0x0040UL
#define FLASH_CR_LOCK 0x0080UL
#define CAL_PROTECTED_PAGE_ADDR 0x0800FE00UL

_Static_assert(CAL_SAFE_PAGE_ADDR + 0x200UL <= CAL_PROTECTED_PAGE_ADDR,
               "safe calibration/settings page must stay below protected page");

/* Settings record lives in the upper half of the same safe page. */
#define SETTINGS_RECORD_OFFSET 0x20UL
#define SETTINGS_RECORD_ADDR (CAL_SAFE_PAGE_ADDR + SETTINGS_RECORD_OFFSET)
#define SETTINGS_RECORD_MAGIC 0x4F4C4353UL /* "S C L O" (little-endian) */
#define SETTINGS_RECORD_VERSION 2UL
#define SETTINGS_HEADER_WORDS 3U
#define SETTINGS_PAYLOAD_WORDS 2U /* 8-byte payload */
#define SETTINGS_RECORD_WORDS 6U /* header(3) + payload(2) + crc(1) */

static uint32_t crc32_bytes(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xffffffffUL;
    for (uint32_t i = 0U; i < length; ++i) {
        crc ^= (uint32_t)data[i];
        for (uint8_t bit = 0U; bit < 8U; ++bit) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1UL));
            crc = (crc >> 1) ^ (0xedb88320UL & mask);
        }
    }
    return ~crc;
}

static uint8_t flash_status(void)
{
    uint32_t status = FLASH_SR_REG;
    if ((status & 0x01UL) != 0UL) {
        return 1U;
    }
    if ((status & 0x04UL) != 0UL) {
        return 2U;
    }
    if ((status & 0x10UL) != 0UL) {
        return 3U;
    }
    return 4U;
}

static uint8_t flash_wait_ready(uint32_t timeout)
{
    uint8_t status = flash_status();
    while (status == 1U && timeout != 0UL) {
        --timeout;
        status = flash_status();
    }
    return (status == 1U) ? 6U : status;
}

static void flash_clear_flags(void)
{
    FLASH_SR_REG = FLASH_SR_REG | FLASH_SR_CLEAR_FLAGS;
}

static void flash_unlock(void)
{
    FLASH_KEY_REG = FLASH_KEY1;
    FLASH_KEY_REG = FLASH_KEY2;
}

static void flash_lock(void)
{
    FLASH_CR_REG |= FLASH_CR_LOCK;
}

static bool flash_erase_safe_page(void)
{
    flash_clear_flags();
    if (flash_wait_ready(0x000b0000UL) != 4U) {
        return false;
    }
    FLASH_CR_REG |= FLASH_CR_PER;
    FLASH_AR_REG = CAL_SAFE_PAGE_ADDR;
    FLASH_CR_REG |= FLASH_CR_STRT;
    bool ok = (flash_wait_ready(0x000b0000UL) == 4U);
    FLASH_CR_REG = FLASH_CR_REG & 0x3ffdUL;
    return ok;
}

static bool flash_program_word(uint32_t address, uint32_t word)
{
    flash_clear_flags();
    if (flash_wait_ready(0x00002000UL) != 4U) {
        return false;
    }
    FLASH_CR_REG |= FLASH_CR_PG;
    *(volatile uint32_t *)(uintptr_t)address = word;
    bool ok = (flash_wait_ready(0x00002000UL) == 4U);
    FLASH_CR_REG = FLASH_CR_REG & 0x3ffeUL;
    return ok;
}

static uint32_t load_word(const volatile uint8_t *base, uint32_t offset)
{
    const volatile uint8_t *p = base + offset;
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24)
         | 0UL;
}

bool storage_load_settings(void)
{
    const volatile uint8_t *record =
        (const volatile uint8_t *)(uintptr_t)SETTINGS_RECORD_ADDR;
    if (load_word(record, 0UL) != SETTINGS_RECORD_MAGIC) {
        return false;
    }
    uint32_t version = load_word(record, 4UL);
    uint32_t payload_len = load_word(record, 8UL);
    if (version == SETTINGS_RECORD_VERSION && payload_len == SETTINGS_PAYLOAD_SIZE) {
        uint8_t bytes[12U + SETTINGS_PAYLOAD_SIZE];
        const uint32_t crc_offset = 12U + SETTINGS_PAYLOAD_SIZE;
        for (uint32_t i = 0U; i < crc_offset; ++i) {
            bytes[i] = record[i];
        }
        if (crc32_bytes(bytes, crc_offset) != load_word(record, crc_offset)) {
            return false;
        }
        return settings_deserialize(&bytes[12]);
    }
    /* Backward-compatible migration from a v23 record (version 1, 4-byte
     * payload).  Existing buzzer/auto-off/averaging choices survive flashing
     * v24; new fields start at their factory defaults and are written back in
     * the current format on the next settings save. */
    if (version == 1UL && payload_len == 4U) {
        uint8_t bytes[12U + 4U];
        for (uint32_t i = 0U; i < sizeof(bytes); ++i) {
            bytes[i] = record[i];
        }
        if (crc32_bytes(bytes, sizeof(bytes)) != load_word(record, 16UL)) {
            return false;
        }
        return settings_deserialize_v1(&bytes[12]);
    }
    return false;
}

bool storage_save_all(void)
{
    if (!g_cal_valid
        || CAL_SAFE_RECORD_ADDR < 0x08001800UL
        || CAL_SAFE_PAGE_ADDR + 0x200UL > CAL_PROTECTED_PAGE_ADDR) {
        return false;
    }

    uint8_t settings_payload[SETTINGS_PAYLOAD_SIZE];
    if (!settings_serialize(settings_payload)) {
        return false;
    }

    uint32_t cal_words[5];
    cal_words[0] = CAL_MAGIC;
    for (uint32_t i = 0UL; i < 4UL; ++i) {
        uint32_t base = i * 4UL;
        cal_words[1U + i] = (uint32_t)g_cal_payload[base]
                          | ((uint32_t)g_cal_payload[base + 1UL] << 8)
                          | ((uint32_t)g_cal_payload[base + 2UL] << 16)
                          | ((uint32_t)g_cal_payload[base + 3UL] << 24);
    }

    uint8_t settings_raw[12U + SETTINGS_PAYLOAD_SIZE];
    for (uint32_t i = 0U; i < 12U; ++i) {
        settings_raw[i] = 0U;
    }
    for (uint32_t i = 0U; i < 4U; ++i) {
        settings_raw[i] = (uint8_t)((SETTINGS_RECORD_MAGIC >> (i * 8UL)) & 0xffUL);
        settings_raw[4U + i] = (uint8_t)((SETTINGS_RECORD_VERSION >> (i * 8UL)) & 0xffUL);
        settings_raw[8U + i] = (uint8_t)((SETTINGS_PAYLOAD_SIZE >> (i * 8UL)) & 0xffUL);
    }
    for (uint32_t i = 0U; i < SETTINGS_PAYLOAD_SIZE; ++i) {
        settings_raw[12U + i] = settings_payload[i];
    }
    const uint32_t crc_len = 12U + SETTINGS_PAYLOAD_SIZE;
    uint32_t settings_crc = crc32_bytes(settings_raw, crc_len);
    uint32_t settings_words[SETTINGS_RECORD_WORDS];
    for (uint32_t w = 0U; w < (uint32_t)SETTINGS_HEADER_WORDS + SETTINGS_PAYLOAD_WORDS; ++w) {
        settings_words[w] = (uint32_t)settings_raw[w * 4UL]
                          | ((uint32_t)settings_raw[w * 4UL + 1UL] << 8)
                          | ((uint32_t)settings_raw[w * 4UL + 2UL] << 16)
                          | ((uint32_t)settings_raw[w * 4UL + 3UL] << 24);
    }
    settings_words[SETTINGS_HEADER_WORDS + SETTINGS_PAYLOAD_WORDS] = settings_crc;

    flash_unlock();
    if (!flash_erase_safe_page()) {
        flash_lock();
        return false;
    }
    bool ok = true;
    for (uint32_t i = 0UL; i < 5UL && ok; ++i) {
        ok = flash_program_word(CAL_SAFE_RECORD_ADDR + i * 4UL, cal_words[i]);
    }
    for (uint32_t i = 0UL; i < SETTINGS_RECORD_WORDS && ok; ++i) {
        ok = flash_program_word(SETTINGS_RECORD_ADDR + i * 4UL, settings_words[i]);
    }
    flash_lock();
    if (!ok) {
        return false;
    }

    const volatile uint8_t *check_cal =
        (const volatile uint8_t *)(uintptr_t)CAL_SAFE_RECORD_ADDR;
    for (uint32_t i = 0UL; i < 5UL; ++i) {
        if (load_word(check_cal, i * 4UL) != cal_words[i]) {
            return false;
        }
    }
    const volatile uint8_t *check_settings =
        (const volatile uint8_t *)(uintptr_t)SETTINGS_RECORD_ADDR;
    for (uint32_t i = 0UL; i < SETTINGS_RECORD_WORDS; ++i) {
        if (load_word(check_settings, i * 4UL) != settings_words[i]) {
            return false;
        }
    }
    return true;
}
#endif /* OPENLCR_FULL_FLASH */
