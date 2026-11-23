#pragma once
#include <stdbool.h>
#include <stdint.h>

// MB85RC256V breakout over bit-banged I2C: PB0 = SDA, PB1 = SCL, PB2 = FRAM power (via 100 Ω).
// Power it once per wake rather than per call (see MB85RC256V.md). Calls return false on a missing ACK.
void fram_on(void);   // ~1 ms
void fram_off(void);  // ~50 ms
bool fram_read(uint16_t addr, void *buf, uint16_t n);
bool fram_write(uint16_t addr, const void *buf, uint16_t n);
bool fram_fill(uint16_t addr, uint8_t value, uint16_t n);
