/* Pure DHT11/DHT22 frame classification and decoding. */
#include "dht_decode.h"

uint8_t dht_detect_type(const uint8_t bytes[5])
{
    uint16_t h22 = (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
    uint16_t t22 = (uint16_t)((((uint16_t)bytes[2] & 0x7fU) << 8)
                              | (uint16_t)bytes[3]);
    if (h22 <= 1000U && t22 <= 800U) {
        return DHT_TYPE_DHT22;
    }
    /* DHT22 requires b0<=3 for valid 0..100% frames; any other valid
     * checksum frame with integer humidity b0 4..100 is treated as DHT11,
     * tolerating clone fractional/sign-byte quirks. */
    if (bytes[0] >= 4U && bytes[0] <= 100U) {
        return DHT_TYPE_DHT11;
    }
    return DHT_TYPE_UNKNOWN;
}

uint16_t dht_humidity_tenths(uint8_t type, const uint8_t bytes[5])
{
    if (type == DHT_TYPE_DHT22) {
        return (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
    }
    return (uint16_t)((uint16_t)bytes[0] * 10U
                    + (uint16_t)((bytes[1] <= 9U) ? bytes[1] : 0U));
}

int16_t dht_temperature_tenths(uint8_t type, const uint8_t bytes[5])
{
    if (type == DHT_TYPE_DHT22) {
        uint16_t raw = (uint16_t)(((uint16_t)(bytes[2] & 0x7fU) << 8)
                                | (uint16_t)bytes[3]);
        return (bytes[2] & 0x80U) ? -(int16_t)raw : (int16_t)raw;
    }
    uint8_t frac = (uint8_t)(bytes[3] & 0x7fU);
    if (frac > 9U) {
        frac = 0U;
    }
    int16_t temp = (int16_t)((int16_t)bytes[2] * 10 + (int16_t)frac);
    return (bytes[3] & 0x80U) ? (int16_t)(-temp) : temp;
}
