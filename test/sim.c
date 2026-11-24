// A simulated ATtiny85 PORTB with the MB85RC256V breakout on PB0-PB2 and the buttons/LEDs on PB3/PB4,
// asserting the datasheet's and the circuit's rules as it goes.
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <avr/io.h>
#include "sim.h"

#define SDA _BV(PB0)
#define SCL _BV(PB1)
#define PWR _BV(PB2)
#define BTN (_BV(PB3) | _BV(PB4))

uint8_t sim_ddrb, sim_portb, GIMSK, PCMSK, sim_mem[0x8000];
bool sim_dead;
int sim_sleeps, sim_nlog;
struct sim_led sim_log[100000];
jmp_buf sim_done;
static double now, t_on, t_off = -1e9, t_scl;  // µs
static bool on, was_low, scl, sda, slave_low, nacked;
static enum { IDLE, DEV, AH, AL, WR, RD } st;
static uint8_t bit, sh;
static uint16_t ptr;
static struct { double end; uint8_t b; } seg[1000];  // the button script
static int nseg, cur;

void sim_hold(uint8_t b, int ms) { seg[nseg].b = b; seg[nseg].end = (nseg ? seg[nseg - 1].end : 0) + ms * 1e3; nseg++; }

static bool byte(uint8_t v) {  // a byte received from the master; returns whether to ACK
    switch (st) {
    case DEV:
        if (v >> 1 != 0x50) { st = IDLE; return false; }
        st = v & 1 ? RD : AH;
        nacked = false;
        return true;
    case AH: ptr = v << 8; st = AL; return true;
    case AL: ptr |= v; st = WR; return true;
    default: sim_mem[ptr++ & 0x7FFF] = v; return true;
    }
}

static void rise(void) {
    if (st == IDLE) return;
    if (bit < 8 && st != RD) sh = sh << 1 | sda;
    if (bit == 8 && st == RD) nacked = sda;
    bit++;
}

static void fall(void) {
    if (st == IDLE) return;
    if (bit == 8) slave_low = st != RD && byte(sh);
    if (bit == 9) {
        bit = 0;
        slave_low = false;
        if (st == RD) {
            if (nacked) { st = IDLE; return; }
            sh = sim_mem[ptr++ & 0x7FFF];
        }
    }
    if (st == RD && bit < 8) slave_low = !(sh & 0x80 >> bit);
}

static void leds(void) {  // logs which LEDs the firmware lights, ignoring blips under 1 ms
    uint8_t s = sim_ddrb & ~sim_portb & BTN;
    if (sim_nlog && sim_log[sim_nlog - 1].s == s) return;
    if (sim_nlog && now - sim_log[sim_nlog - 1].t < 1000) sim_nlog--;
    if (!sim_nlog || sim_log[sim_nlog - 1].s != s) sim_log[sim_nlog++] = (struct sim_led){ now, s };
}

static void step(void) {
    while (cur < nseg && now >= seg[cur].end) cur++;
    if (nseg && cur == nseg) longjmp(sim_done, 1);  // script over
    // A button pin driven high would short VCC to GND while its button is pressed (what the optional
    // 330 Ω resistors guard against), so it must never happen, pressed or not.
    assert(!(sim_ddrb & sim_portb & BTN));
    leds();

    assert(!(sim_portb & (SDA | SCL)));                 // SDA/SCL only ever pulled low or released
    bool high = !sim_dead && sim_ddrb & sim_portb & PWR, low = sim_ddrb & ~sim_portb & PWR;
    if (low && !was_low) assert(now - t_off >= 50000);  // only clamp VCC after the 50 ms fall time
    was_low = low;
    if (high != on) {  // power edge: bus idle, address counter undefined
        on = high;
        if (on) t_on = now; else t_off = now;
        st = IDLE;
        slave_low = false;
        ptr = rand();
        scl = sda = on;
        t_scl = now;
        return;
    }
    if (!on) return;
    bool c = !(sim_ddrb & SCL), d = !(sim_ddrb & SDA) && !slave_low;
    if (now - t_on < 500) assert(c && d);  // tpu: lines high for 0.5 ms after power-up
    if (c == scl && d == sda) return;
    assert(c == scl || d == sda);          // one line per edge
    if (c != scl) {
        assert(now - t_scl >= (scl ? 4.0 : 4.7));  // Standard-mode tHIGH / tLOW
        t_scl = now;
        scl = c;
        if (c) rise(); else { fall(); sda = !(sim_ddrb & SDA) && !slave_low; }
    } else {
        sda = d;
        if (scl) { st = d ? IDLE : DEV; bit = 0; }  // STOP / START
    }
}

void _delay_us(double us) { step(); now += us; }
uint8_t *sim_reg(uint8_t *r) { step(); return r; }

uint8_t sim_pinb(void) {
    step();
    uint8_t pressed = cur < nseg ? seg[cur].b : 0, up = ~sim_ddrb & sim_portb & BTN;
    uint8_t floating = ~sim_ddrb & ~sim_portb & BTN;  // reads as noise
    return (on ? (sda ? SDA : 0) | (scl ? SCL : 0) : 0) | ((up | (floating & rand())) & ~pressed);
}

void sim_sleep(void) {
    step();
    assert(GIMSK & _BV(PCIE) && (PCMSK & BTN) == BTN);  // either button wakes it...
    assert(!(sim_ddrb & BTN) && (sim_portb & BTN) == BTN);  // ...via the pull-ups, LEDs off
    assert(!on && was_low);                              // FRAM unpowered
    sim_sleeps++;
    while (cur < nseg && !seg[cur].b) now = seg[cur++].end;  // until a button is pressed
    if (cur == nseg) longjmp(sim_done, 1);
}
