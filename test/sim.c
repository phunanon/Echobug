// A simulated ATtiny85 PORTB with buttons 1-3 on PB2-PB0 and the LEDs on PB3/PB4, asserting the
// circuit's rules as it goes.
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <avr/io.h>
#include "sim.h"

#define KEYS 7
#define LEDS (_BV(PB3) | _BV(PB4))

uint8_t sim_ddrb, sim_portb, GIMSK, PCMSK;
int sim_sleeps, sim_nlog;
struct sim_led sim_log[100000];
jmp_buf sim_done;
static double now;  // µs
static struct { double end; uint8_t b; } seg[1000];  // the button script
static int nseg, cur;

void sim_hold(uint8_t b, int ms) { seg[nseg].b = b; seg[nseg].end = (nseg ? seg[nseg - 1].end : 0) + ms * 1e3; nseg++; }

static void leds(void) {  // logs which LEDs the firmware lights, ignoring blips under 1 ms
    uint8_t s = sim_ddrb & sim_portb & LEDS;
    if (sim_nlog && sim_log[sim_nlog - 1].s == s) return;
    if (sim_nlog && now - sim_log[sim_nlog - 1].t < 1000) sim_nlog--;
    if (!sim_nlog || sim_log[sim_nlog - 1].s != s) sim_log[sim_nlog++] = (struct sim_led){ now, s };
}

static void step(void) {
    while (cur < nseg && now >= seg[cur].end) cur++;
    if (nseg && cur == nseg) longjmp(sim_done, 1);  // script over
    assert(!(sim_ddrb & KEYS));  // a button pin driven high would short VCC to GND when pressed
    leds();
}

void _delay_us(double us) { step(); now += us; }
uint8_t *sim_reg(uint8_t *r) { step(); return r; }

uint8_t sim_pinb(void) {
    step();
    uint8_t pressed = cur < nseg ? seg[cur].b : 0, up = ~sim_ddrb & sim_portb & KEYS;
    uint8_t floating = ~sim_ddrb & ~sim_portb & KEYS;  // reads as noise
    return (up | (floating & rand())) & ~pressed;
}

void sim_sleep(void) {
    step();
    assert(GIMSK & _BV(PCIE) && (PCMSK & KEYS) == KEYS);  // any button wakes it...
    assert((sim_portb & (KEYS | LEDS)) == KEYS);  // ...via the pull-ups, LEDs off
    sim_sleeps++;
    while (cur < nseg && !seg[cur].b) now = seg[cur++].end;  // until a button is pressed
    if (cur == nseg) longjmp(sim_done, 1);
}
