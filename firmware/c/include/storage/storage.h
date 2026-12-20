/* Persistent safe-page storage for calibration + user settings.
 *
 * Only the safe page at 0x0800FC00 is ever erased or programmed.  The
 * protected stock calibration page 0x0800FE00-0x08010000 is excluded by the
 * linker region and by static/runtime guards here.
 *
 * Layout on the safe page (512 bytes):
 *   0x00 : stock-layout calibration record (magic + 16-byte payload, 20 B)
 *   0x20 : settings record:
 *          u32 magic, u32 version, u32 payload_length,
 *          u8 payload[4], u32 crc32(header + payload)
 * Both records are written together because the page erases as a unit.
 */
#ifndef OPENLCR_C_STORAGE_H
#define OPENLCR_C_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

/* Load persisted settings from the safe page into RAM.  Returns false when
 * the record is missing/corrupt; the caller keeps factory defaults. */
bool storage_load_settings(void);

/* Erase and rewrite the safe page with the current calibration payload and
 * settings, then verify the programmed words.  Never touches the protected
 * page.  Requires a valid calibration payload in RAM. */
bool storage_save_all(void);

#endif /* OPENLCR_C_STORAGE_H */
