/* Pure DHT11/DHT22 frame interpretation used by firmware and host tests. */
#ifndef OPENLCR_C_DHT_DECODE_H
#define OPENLCR_C_DHT_DECODE_H

#include <stdint.h>

#define DHT_TYPE_UNKNOWN 0U
#define DHT_TYPE_DHT11   1U
#define DHT_TYPE_DHT22   2U

/* Classify a checksum-valid 5-byte DHT frame.  DHT11 integer bytes are
 * disjoint from DHT22 16-bit magnitude ranges for real sensor readings. */
uint8_t dht_detect_type(const uint8_t bytes[5]);

/* Decode humidity/temperature in tenths (0.1 %RH / 0.1 C). */
uint16_t dht_humidity_tenths(uint8_t type, const uint8_t bytes[5]);
int16_t dht_temperature_tenths(uint8_t type, const uint8_t bytes[5]);

#endif /* OPENLCR_C_DHT_DECODE_H */
