// Hardware smoke test: inverts the last FRAM byte, checks it, and restores it.
// The right LED (PB3) lights on success, the left LED (PB4) on failure.
#include <avr/io.h>
#include "fram.h"

int main(void) {
    uint8_t a, b, c;
    fram_on();
    bool ok = fram_read(0x7FFF, &a, 1) && fram_fill(0x7FFF, ~a, 1) && fram_read(0x7FFF, &b, 1)
           && fram_fill(0x7FFF, a, 1) && fram_read(0x7FFF, &c, 1) && (a ^ b) == 0xFF && c == a;
    fram_off();
    DDRB |= ok ? _BV(PB3) : _BV(PB4);  // output low lights the LED
    for (;;);
}
