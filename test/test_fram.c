#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <avr/io.h>
#include "fram.h"

#include "sim.h"

int main(void) {
    uint8_t buf[64], out[64];
    for (int i = 0; i < 64; i++) buf[i] = i * 37 + 1;

    assert(!fram_write(0, buf, 1));  // unpowered: a dead bus isn't mistaken for an ACK
    fram_on();
    assert(fram_write(0x1234, buf, 64) && !memcmp(sim_mem + 0x1234, buf, 64));
    assert(fram_read(0x1234, out, 64) && !memcmp(out, buf, 64));

    fram_off();
    (void)PINB;  // let the simulator see PB2 clamped low
    fram_on();
    memset(out, 0, 64);
    assert(fram_read(0x1234, out, 64) && !memcmp(out, buf, 64));  // survives a power cycle

    assert(fram_write(0x7FFE, buf, 4));  // wraps at the end of memory
    assert(sim_mem[0x7FFF] == buf[1] && sim_mem[0] == buf[2] && sim_mem[1] == buf[3]);
    assert(fram_read(0x7FFF, out, 2) && out[0] == buf[1] && out[1] == buf[2]);

    assert(fram_read(5, out, 0));                           // leaves the FRAM mid-byte...
    assert(fram_read(0x1234, out, 1) && out[0] == buf[0]);  // ...and the software reset recovers it

    assert(fram_fill(0, 0, 0x8000));  // wipe
    for (int i = 0; i < 0x8000; i++) assert(!sim_mem[i]);
    fram_off();
    puts("All FRAM tests passed");
}
