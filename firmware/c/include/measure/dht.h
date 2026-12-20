/* Experimental DHT11/DHT22 bit-banged reader on socket pins 1/2/3.
 *
 * Three-pin DHT modules come in several pin orders (VDD/DATA/GND,
 * GND/VDD/DATA, ...), so dht_power_on() accepts an explicit role mapping.
 * The caller (manual.c) probes the six permutations and locks onto the first
 * one that responds.  Sensor current is supplied through the probe frontend
 * resistors, whose drive/current capability is not characterized; a
 * 4.7k-10k pull-up from DATA to VDD is recommended (many modules include one).
 * Treat this mode as experimental and keep leads short.
 */
#ifndef OPENLCR_C_DHT_H
#define OPENLCR_C_DHT_H

#include <stdbool.h>
#include <stdint.h>

#define DHT_PINOUT_CANDIDATES 6U

typedef enum {
    DHT_OK = 0,
    DHT_TIMEOUT = 1,
    DHT_CHECKSUM = 2
} dht_status_t;

/* Socket roles are zero-based: 0 = socket pin 1, 1 = pin 2, 2 = pin 3. */
typedef struct {
    uint8_t vdd;  /* socket role supplying sensor VDD */
    uint8_t data; /* socket role connected to sensor DATA */
    uint8_t gnd;  /* socket role supplying sensor GND */
} dht_pinout_t;

/* Fixed candidate order: V-D-G, G-V-D, G-D-V, V-G-D, D-V-G, D-G-V
 * (pin 1/2/3 function order).  Returns false for out-of-range index/null. */
bool dht_pinout_candidate(uint8_t index, dht_pinout_t *out);

/* Power the sensor according to pinout (distinct roles 0..2), release DATA
 * with the role's sense input pulled up, and select it for dht_read(). */
bool dht_power_on(const dht_pinout_t *pinout);
void dht_power_off(void);
/* strong_pullup=true also enables the internal pull-up on the DATA sense pin
 * (fallback for modules lacking an external pull-up); false leaves sense floating. */
bool dht_read(uint8_t out[5], dht_status_t *status, bool strong_pullup);

#endif /* OPENLCR_C_DHT_H */
