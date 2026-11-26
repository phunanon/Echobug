// Echobug firmware: see README.md for the modes. Each mode function returns the next mode.
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/power.h>
#include <avr/sleep.h>
#include <util/delay.h>
#include "fram.h"

#define L _BV(PB3)  // left (yellow) button/LED: trit 1
#define R _BV(PB4)  // right (red) button/LED: trit 2
#define B (L | R)   // both: trit 3
#define NEVER 0xFFFF

enum { DOZE, COMPOSE, COMMAND, HAND, QUICK, WIPE };

static uint8_t leds, blink, state;  // LEDs to light; ticks until they go out; quick replay's lit LEDs
static uint8_t play, phase;         // hand replay's looping triplet (0: none); ticks into its cycle
static uint16_t left, end;   // ticks until input() times out; bytes stored (each a nonzero triplet)

EMPTY_INTERRUPT(PCINT0_vect);  // a button press only needs to wake the chip

// Reads the buttons, then lights `leds`. A button pin is never driven high, since a pressed button
// would short it to GND: an LED is lit by output low, a button read via the pull-up.
static uint8_t poll(void) {
    DDRB &= ~B;      // inputs first...
    PORTB |= B;      // ...then pull-ups
    _delay_us(10);
    uint8_t b = ~PINB & B;
    PORTB &= ~leds;  // pull-ups off first...
    DDRB |= leds;    // ...then output low
    return b;
}

static uint8_t tick(void) {  // one 10 ms tick
    if (blink && !--blink) leds = 0;
    if (play) {  // each trit lit 400 ms then dark 100 ms, then 1 s dark
        uint8_t s = phase / 50;
        leds = s < 3 && phase % 50 < 40 ? (play >> (4 - 2 * s) & 3) << 3 : 0;
        phase = (phase + 1) % 250;
    }
    uint8_t b = poll();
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
    // A press during the sweep skips sleeping; the unlit tick leaves the buttons as pulled-up inputs
    if (!(show(L, 100) || show(R, 100) || tick())) {
        fram_off();
        cli();
        sleep_enable();
        sleep_bod_disable();
        sei();  // takes effect after the next instruction, so a press can't slip in before sleeping
        sleep_cpu();
        sleep_disable();
    }
    fram_on();  // even if sleep was skipped, as the FRAM is off at power-up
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
    flash(B, 1);
    for (uint8_t c = 0;;) {  // c: trits so far, two bits each
        if (!c) left = 6000;
        uint8_t t = input(100);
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
    flash(B, 2);
    left = 6000;
    uint8_t a = input(NEVER);
    if (!a) return COMPOSE;
    if (a == 3) return end ? WIPE : COMMAND;  // nothing to wipe
    left = 6000;
    uint8_t b = input(NEVER);
    switch (a * 10 + b) {
    case 11: return COMPOSE;
    case 12: return end ? HAND : COMMAND;  // nothing to replay
    case 21: return end ? QUICK : COMMAND;
    }
    return b ? COMMAND : COMPOSE;  // unknown sequence: start over
}

static uint8_t hand(void) {
    flash(B, 3);
    for (uint16_t i = 0;;) {
        if (!(play = at(i))) return fail(4);
        phase = 0;
        left = 6000;
        uint8_t t = input(NEVER);
        play = leds = 0;
        if (!t) return COMPOSE;
        if (t == 3) return COMMAND;
        if (t == 1 ? !i : i + 1 == end) flash(B, 3);  // already at the beginning or end
        else i += t == 1 ? -1 : 1;
    }
}

// Quick replay: both LEDs act as one light (so a camera needn't tell them apart), toggling for each
// trit and staying that way for 150 ms (4.5 camera frames at 30 fps) per unit of the trit. Blocks of up
// to 9 triplets end with a checksum triplet (sum of the triplets' values 0-26, mod 27), then a toggle
// held for 750 ms.
static bool hold(uint8_t n) { return show(state ^= B, n * 15); }  // returns whether a button was pressed
static bool send(uint8_t v) {
    for (int8_t s = 4; s >= 0; s -= 2)
        if (hold(v >> s & 3)) return true;
    return false;
}

static uint8_t quick(void) {
    uint8_t sum = 0;
    state = 0;
    if (show(0, 500)) return COMMAND;
    for (uint16_t i = 0;; i++) {
        if (i && (i % 9 == 0 || i == end)) {
            sum %= 27;
            if (send((sum / 9 + 1) << 4 | (sum / 3 % 3 + 1) << 2 | (sum % 3 + 1)) || hold(5) || i == end)
                return COMMAND;
            sum = 0;
        }
        uint8_t v = at(i);
        if (!v) return fail(4);
        sum += (v >> 4) * 9 + (v >> 2 & 3) * 3 + (v & 3) - 13;
        if (send(v)) return COMMAND;
    }
}

static uint8_t wipe(void) {
    flash(B, 4);
    uint8_t t;
    do left = 500; while ((t = input(300)) && t != 4);
    if (!t) return COMPOSE;
    for (uint16_t a = 0; a < 0x8000; a += 32) {  // in ~27 ms chunks, strobing the LEDs: lit 1 in 8
        leds = a & 224 ? 0 : B;
        poll();
        if (!fram_fill(a, 0, 32)) return fail(4);
    }
    end = 0;
    return COMPOSE;
}

int main(void) {
    static uint8_t (*const mode[])(void) = { doze, compose, command, hand, quick, wipe };
    clock_prescale_set(clock_div_8);  // 8 MHz → 1 MHz (see the Makefile's fuses)
    GIMSK = _BV(PCIE);
    PCMSK = B;
    set_sleep_mode(SLEEP_MODE_PWR_DOWN);
    sei();
    for (uint8_t m = DOZE;;) settle(), m = mode[m]();  // every mode starts with the buttons released
}
