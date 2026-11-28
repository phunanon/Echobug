// Echobug firmware: see README.md for the modes. Each mode function returns the next mode.
#include <avr/eeprom.h>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/power.h>
#include <avr/sleep.h>
#include <stdbool.h>
#include <util/delay.h>

#define L _BV(PB3)  // left (yellow) LED; trit 1
#define R _BV(PB4)  // right (red) LED; trit 2
#define B (L | R)   // both LEDs; trit 3
#define KEYS (_BV(PB2) | _BV(PB1) | _BV(PB0))  // buttons 1-3, to GND
#define EMPTY 0xFF  // an erased EEPROM byte
#define NEVER 0xFFFF

enum { DOZE, COMPOSE, COMMAND, HAND, QUICK, WIPE };

static uint8_t EEMEM notes[E2END + 1];  // one triplet per byte, then EMPTY
static uint8_t leds, blink, state;  // LEDs to light; ticks until they go out (0: never); quick replay's lit LEDs
static uint8_t tap, held;           // input()'s tap so far, lit until it registers; ticks it's been lit
static bool mute;                   // presses unlit until all buttons are released
static uint8_t play, phase;         // hand replay's looping triplet (0: none); ticks into its cycle
static uint16_t left, end;   // ticks until input() times out; triplets stored

EMPTY_INTERRUPT(PCINT0_vect);  // a button press only needs to wake the chip

// Returns the buttons pressed (pulled up) as their trits' LEDs. Lights those and any tap in progress
// (unless muted) in place of `leds` (output high), after ~70 ms dark if they're the same as `leds`.
static uint8_t poll(void) {
    uint8_t b = ~PINB;
    b = b & _BV(PB0) ? B : (b & _BV(PB2) ? L : 0) | (b & _BV(PB1) ? R : 0);
    if (!b) mute = false;
    uint8_t p = mute ? 0 : b | tap;
    held = p ? held + (held < 8) : 0;
    PORTB = (!p ? leds : p == leds && held < 8 ? 0 : p) | KEYS;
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

// Lights m for n ticks, or until a button is pressed (unless muted); returns whether one was
static bool show(uint8_t m, uint16_t n) {
    bool b = false;
    for (leds = m, blink = 0; n-- && !b;) b = tick() && !mute;
    leds = 0;
    return b;
}

static void flash(uint8_t m, uint8_t n) { while (n--) show(m, 15), show(0, 15); }
static void blip(uint8_t m) { leds = m; blink = 15; }  // a flash that doesn't hold up input
static void stick(uint8_t m) { leds = m; blink = 0; }  // lights m until changed
static uint8_t fail(uint8_t n) { while (n--) show(R, 25), show(L, 25); return COMMAND; }
static void settle(void) { for (uint8_t n = 0; n < 100;) n = tick() ? 0 : n + 1; }  // 1 s unpressed

// Returns a tap's trit (1-3) on release, 4 | trit once a button in `keys` (bit per trit) is held for `hold`
// ticks (then going dark until it's released), or 0 once `left` runs out with nothing pressed.
static uint8_t input(uint16_t hold, uint8_t keys) {
    uint8_t gap = 0, t = 0;  // gap: consecutive unpressed ticks, so a single bouncy one isn't a release
    for (uint16_t h = 0;;) {
        uint8_t b = tick();
        if (left) left--;
        h = keys >> (b >> 3) & 1 ? h + 1 : 0;
        if (h == hold) { mute = true; leds = 0; t = 4 | b >> 3; break; }
        if (b) tap |= b, gap = 0;
        else if (tap) { if (++gap == 2) { t = tap >> 3; break; } }
        else if (!left) break;
    }
    tap = 0;
    return t;
}

static uint8_t at(uint16_t i) { return eeprom_read_byte(&notes[i]); }

static uint8_t doze(void) {
    // A press during the sweep skips sleeping; the unlit tick turns the LEDs off
    if (!(show(L, 100) || show(R, 100) || tick())) {
        cli();
        sleep_enable();
        sleep_bod_disable();
        sei();  // takes effect after the next instruction, so a press can't slip in before sleeping
        sleep_cpu();
        sleep_disable();
    }
    left = 0;  // the waking press: holding 3 for 1 s goes to command mode, otherwise compose
    return input(100, 1 << 3) == 7 ? COMMAND : COMPOSE;
}

static uint8_t compose(void) {
    flash(B, 1);
    if (end && end < sizeof notes && at(end - 1) != 0x3F) eeprom_write_byte(&notes[end++], 0x3F);  // 333 separates sessions
    for (uint8_t c = 0;;) {  // c: trits so far, two bits each
        if (!c) left = 6000;
        uint8_t t = input(100, 1 << 3);
        if (t == 7) return COMMAND;
        if (!t && !c) return DOZE;
        if (!t) { c = 0; show(L, 15); show(R, 15); continue; }  // 5 s since the first trit: discard
        if (!c) left = 500;
        stick(t << 3);  // the trit stays lit until the next
        if ((c = c << 2 | t) < 0x10) continue;
        if (end == sizeof notes) return fail(10);
        eeprom_write_byte(&notes[end++], c);
        c = 0;
        blip(B);  // saved
    }
}

static uint8_t command(void) {
    flash(B, 2);
    left = 6000;
    uint8_t a = input(NEVER, 0);
    if (!a) return COMPOSE;
    if (a == 3) return end ? WIPE : COMMAND;  // nothing to wipe
    left = 6000;
    stick(a << 3);  // the first tap stays lit until the second
    uint8_t b = input(NEVER, 0);
    leds = 0;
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
        play = at(i);
        phase = 0;
        while (mute) tick();  // a held 1 or 2 is still down
        left = 6000;
        uint8_t t = input(100, 1 << 1 | 1 << 2);
        play = leds = 0;
        if (!t) return COMPOSE;
        if (t == 3) return COMMAND;
        uint16_t to = t & 1 ? 0 : end - 1;  // 1 seeks backwards, 2 forwards; held, all the way
        if (i != to) i = t & 4 ? to : t & 1 ? i - 1 : i + 1;
        if (i == to) for (uint8_t n = 0; n < 21; n++) show(n & 1 ? (t & 3) << 3 : 0, 5);  // 1 s fast
    }
}

// Quick replay: just the red LED (one spot for a camera to find, and no yellow reflections), toggling for each
// trit and staying that way for its 1-3 units: n units lasting 150n ms dark, or 50 ms less lit (a camera's
// timing is off by up to a frame or so whatever the length, so they're 150 ms apart, but the shortest needn't
// be as long, except dark: in the dark, a camera's long exposures read the LED as lit if it was for a sliver
// of one, so a dark spell needs room for a whole one). Blocks of up to 9 triplets end with a checksum triplet
// (sum of the triplets' values 0-26, mod 27), then a toggle held for 5 units. Each triplet is sent as another, so that the commonest characters take the fewest units:
// space, A-F (digits 0-5, as in times), G-J (6-9), then the other letters by frequency in English.
static const uint8_t tx[27] = {  // by value: A-Z, space
    0x16, 0x19, 0x25, 0x17, 0x1A, 0x1D, 0x26, 0x29, 0x35, 0x1B, 0x3D, 0x39, 0x2B,
    0x2A, 0x27, 0x3A, 0x3E, 0x36, 0x2D, 0x1E, 0x1F, 0x2F, 0x2E, 0x3B, 0x37, 0x3F, 0x15,
};
static uint8_t val(uint8_t v) { return (v >> 4) * 9 + (v >> 2 & 3) * 3 + (v & 3) - 13; }  // 111-333 to 0-26
static bool hold(uint8_t n) { state ^= R; return show(state, n * 15 - (state ? 5 : 0)); }  // whether a button was pressed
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
        uint8_t v = tx[val(at(i))];
        sum += val(v);
        if (send(v)) return COMMAND;
    }
}

static uint8_t wipe(void) {
    flash(B, 4);
    uint8_t t;
    do left = 500; while ((t = input(300, 1 << 3)) == 3);  // a tap of 3 waits again
    if (t != 7) return COMPOSE;
    for (uint16_t i = 0; i < sizeof notes; i++) eeprom_update_byte(&notes[i], EMPTY);
    end = 0;
    for (uint8_t n = 14; n--;) show(0, 19), show(B, 3);  // strobe for 3 s
    return COMPOSE;
}

int main(void) {
    static uint8_t (*const mode[])(void) = { doze, compose, command, hand, quick, wipe };
    clock_prescale_set(clock_div_8);  // 8 MHz → 1 MHz (see the Makefile's fuses)
    PORTB = KEYS;  // pull-ups on
    DDRB = B;      // LEDs driven, off
    GIMSK = _BV(PCIE);
    PCMSK = KEYS;
    set_sleep_mode(SLEEP_MODE_PWR_DOWN);
    sei();
    while (end < sizeof notes && at(end) != EMPTY) end++;
    for (uint8_t m = DOZE;;) settle(), m = mode[m]();  // every mode starts with the buttons released
}
