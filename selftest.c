// Hardware smoke test: inverts the last FRAM byte, checks it, and restores it.
// The left LED (PB3) blinks on success; the right LED (PB4) stays lit on failure.
#include <avr/io.h>
#include <avr/power.h>
#include <util/delay.h>
#include "fram.h"

int main(void) {
    uint8_t a, b, c;
    clock_prescale_set(clock_div_8);  // 8 MHz → 1 MHz (see the Makefile's fuses)
    fram_on();
    bool ok = fram_read(0x7FFF, &a, 1) && fram_fill(0x7FFF, ~a, 1) && fram_read(0x7FFF, &b, 1)
           && fram_fill(0x7FFF, a, 1) && fram_read(0x7FFF, &c, 1) && (a ^ b) == 0xFF && c == a;
    fram_off();
    if (!ok) DDRB |= _BV(PB4);  // output low lights the LED
    while (ok) DDRB ^= _BV(PB3), _delay_ms(250);
    for (;;);
}
