// Echobug firmware: see README.md for the modes. Each mode function returns the next mode.
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/sleep.h>
#include <util/delay.h>
#include "fram.h"

#define R _BV(PB3)  // right button/LED: trit 1
#define L _BV(PB4)  // left button/LED: trit 2
#define B (R | L)   // both: trit 3
#define NEVER 0xFFFF

enum { DOZE, COMPOSE, COMMAND, HAND, QUICK, WIPE };

static uint8_t leds, blink, state;  // LEDs to light; ticks until they go out; quick replay's LED state
static uint16_t left, end;   // ticks until input() times out; bytes stored (each a nonzero triplet)

EMPTY_INTERRUPT(PCINT0_vect);  // a button press only needs to wake the chip

// One 10 ms tick: reads the buttons, then lights `leds`. A button pin is never driven high, since a
// pressed button would short it to GND: an LED is lit by output low, a button read via the pull-up.
static uint8_t tick(void) {
    if (blink && !--blink) leds = 0;
    DDRB &= ~B;      // inputs first...
    PORTB |= B;      // ...then pull-ups
    _delay_us(10);
    uint8_t b = ~PINB & B;
    PORTB &= ~leds;  // pull-ups off first...
    DDRB |= leds;    // ...then output low
    _delay_ms(10);
    return b;
}

static uint8_t show(uint8_t m, uint16_t n) {  // lights m for n ticks; returns buttons pressed meanwhile
    uint8_t b = 0;
    for (leds = m, blink = 0; n--;) b |= tick();
    leds = 0;
    return b;
}

static void flash(uint8_t m, uint8_t n) { while (n--) show(m, 15), show(0, 15); }
static void blip(uint8_t m) { leds = m; blink = 15; }  // a flash that doesn't hold up input
static uint8_t fail(uint8_t n) { while (n--) show(R, 25), show(L, 25); return COMMAND; }
static void settle(void) { for (uint8_t n = 0; n < 100;) n = tick() ? 0 : n + 1; }  // 1 s unpressed

// Returns a tap's trit (1-3) on release, 4 once both buttons are held for `hold` ticks, or 0 once
// `left` runs out with nothing pressed.
static uint8_t input(uint16_t hold) {
    uint8_t seen = 0, gap = 0;  // gap: consecutive unpressed ticks, so a single bouncy one isn't a release
    for (uint16_t h = 0;;) {
        uint8_t b = tick();
        if (left) left--;
        h = b == B ? h + 1 : 0;
        if (h == hold) return 4;
        if (b) seen |= b, gap = 0;
        else if (seen) { if (++gap == 2) return seen >> 3; }
        else if (!left) return 0;
    }
}

static uint8_t at(uint16_t i) { uint8_t v = 0; fram_read(i, &v, 1); return v; }  // 0 on failure

static uint8_t doze(void) {
    fram_off();
    cli();
    sleep_enable();
    sleep_bod_disable();
    sei();  // takes effect after the next instruction, so a press can't slip in before sleeping
    sleep_cpu();
    sleep_disable();
    fram_on();
    uint16_t lo = 0, hi = 0x8000;  // binary search for the first empty byte
    while (lo < hi) {
        uint16_t mid = (lo + hi) / 2;
        uint8_t v;
        if (!fram_read(mid, &v, 1)) return fail(4);
        if (v) lo = mid + 1; else hi = mid;
    }
    end = lo;
    return COMPOSE;
}

static uint8_t compose(void) {
    settle();
    flash(B, 1);
    for (uint8_t c = 0;;) {  // c: trits so far, two bits each
        if (!c) left = 6000;
        uint8_t t = input(300);
        if (t == 4) return COMMAND;
        if (!t && !c) return DOZE;
        if (!t) { c = 0; blip(B); continue; }  // 5 s since the first trit: discard
        if (!c) left = 500;
        if ((c = c << 2 | t) < 0x10) continue;
        if (end == 0x8000) return fail(10);
        if (!fram_write(end, &c, 1)) return fail(4);
        end++;
        c = 0;
        blip(R);
    }
}

static uint8_t command(void) {
    settle();
    flash(B, 2);
    left = 6000;
    uint8_t a = input(NEVER);
    if (!a) return COMPOSE;
    if (a == 3) return WIPE;
    left = 6000;
    uint8_t b = input(NEVER);
    switch (a * 10 + b) {
    case 11: return COMPOSE;
    case 12: return HAND;
    case 21: return QUICK;
    }
    return b ? COMMAND : COMPOSE;  // unknown sequence: start over
}

static uint8_t hand(void) {
    bool skip = false;
    for (uint16_t i = 0; i < end; i++) {
        uint8_t v = at(i);
        if (!v) return fail(4);
        if (skip) { skip = v != 0x3F; continue; }  // skipping to after the next 333
        for (int8_t s = 4; s >= 0; s -= 2) {
            leds = (v >> s & 3) << 3;
            left = 6000;
            uint8_t t = input(NEVER);
            show(0, 10);  // blank between states
            if (t == 3) return COMMAND;
            if (!t) return COMPOSE;
            if (t == 2) { skip = v != 0x3F; break; }
        }
    }
    return COMMAND;
}

// Quick replay: the LEDs' four states (off, R, L, both) step forward by each trit, so every trit
// changes them, for 100 ms (3 camera frames at 30 fps). Blocks of up to 9 triplets end with a
// checksum triplet (sum of the triplets' values 0-26, mod 27), then hold for 500 ms.
static bool send(uint8_t v) {  // returns whether a button was pressed
    for (int8_t s = 4; s >= 0; s -= 2)
        if (show((state = (state + (v >> s & 3)) & 3) << 3, 10)) return true;
    return false;
}

static uint8_t quick(void) {
    uint8_t sum = 0;
    state = 0;
    if (show(0, 500)) return COMPOSE;
    for (uint16_t i = 0;; i++) {
        if (i % 9 == 0 || i == end) {
            sum %= 27;
            if (i && send((sum / 9 + 1) << 4 | (sum / 3 % 3 + 1) << 2 | (sum % 3 + 1))) return COMPOSE;
            if (show(state << 3, 50) || i == end) return COMPOSE;
            sum = 0;
        }
        uint8_t v = at(i);
        if (!v) return fail(4);
        sum += (v >> 4) * 9 + (v >> 2 & 3) * 3 + (v & 3) - 13;
        if (send(v)) return COMPOSE;
    }
}

static uint8_t wipe(void) {
    flash(B, 3);
    uint8_t t;
    do left = 1000; while ((t = input(500)) && t != 4);
    if (!t) return COMPOSE;
    leds = B;
    tick();  // lit while wiping (~16 s)
    if (!fram_fill(0, 0, 0x8000)) return fail(4);
    end = 0;
    flash(B, 17);
    return COMPOSE;
}

int main(void) {
    static uint8_t (*const mode[])(void) = { doze, compose, command, hand, quick, wipe };
    GIMSK = _BV(PCIE);
    PCMSK = B;
    set_sleep_mode(SLEEP_MODE_PWR_DOWN);
    sei();
    flash(R, 1);
    flash(L, 1);
    for (uint8_t m = DOZE;;) m = mode[m]();
}
