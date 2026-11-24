#include <avr/io.h>
#include <util/delay.h>
#include "fram.h"

#define SDA _BV(PB0)
#define SCL _BV(PB1)
#define PWR _BV(PB2)

// SDA/SCL are open-drain: DDR set pulls the line low, DDR clear releases it to the breakout's
// pull-ups. Their PORT bits are never set. 5+ µs per edge keeps to Standard-mode (100 kHz)
// timing; at 1 MHz, call overhead makes it ~20 µs (a ~13 kHz clock, ~27 ms per 32-byte write).
static void line(uint8_t m, bool high) {
    if (high) DDRB &= ~m; else DDRB |= m;
    _delay_us(5);
}

static void start(void) { line(SDA, 1); line(SCL, 1); line(SDA, 0); line(SCL, 0); }
static void stop(void) { line(SDA, 0); line(SCL, 1); line(SDA, 1); }

static bool bit(bool b) {  // clocks out b, returns what SDA actually was
    line(SDA, b);
    line(SCL, 1);
    b = PINB & SDA;
    line(SCL, 0);
    return b;
}

static bool tx(uint8_t v) {
    for (uint8_t m = 0x80; m; m >>= 1) bit(v & m);
    return !bit(1);  // ACK: the FRAM pulls SDA low
}

static uint8_t rx(bool ack) {
    uint8_t v = 0;
    for (uint8_t i = 8; i--;) v = v << 1 | bit(1);
    bit(!ack);
    return v;
}

// Datasheet software reset (9 × START + a 1 bit), then address the FRAM at a.
// A dead bus reads low, which would look like an ACK, so the reset's last bit must read high.
static bool begin(uint16_t a) {
    bool idle = false;
    for (uint8_t i = 9; i--;) { start(); idle = bit(1); }
    start();
    return idle && tx(0xA0) && tx(a >> 8) && tx(a);
}

static bool write(uint16_t a, const uint8_t *p, uint16_t n, uint8_t step) {
    bool ok = begin(a);
    for (; ok && n; n--, p += step) ok = tx(*p);
    stop();
    return ok;
}

bool fram_write(uint16_t a, const void *p, uint16_t n) { return write(a, p, n, 1); }
bool fram_fill(uint16_t a, uint8_t v, uint16_t n) { return write(a, &v, n, 0); }

bool fram_read(uint16_t a, void *buf, uint16_t n) {
    uint8_t *p = buf;
    bool ok = begin(a) && (start(), tx(0xA1));
    while (ok && n--) *p++ = rx(n);  // ACK every byte but the last
    stop();
    return ok;
}

void fram_on(void) {
    PORTB |= PWR;
    DDRB |= PWR;
    _delay_ms(1);  // supply rise (~10 µs) plus tpu (0.5 ms) with SDA/SCL released
}

void fram_off(void) {
    DDRB &= ~PWR;   // float, so VCC decays slowly enough for the ≥ 0.5 ms fall time
    PORTB &= ~PWR;
    _delay_ms(50);  // the datasheet's maximum fall time
    DDRB |= PWR;    // then hold it at 0 V
}
