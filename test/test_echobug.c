// Runs the firmware against the simulator (test/sim.c), which asserts throughout that a button pin is
// never driven. Each test runs in its own process, so the firmware starts fresh as on power-up.
#define _POSIX_C_SOURCE 200809L  // fork()
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "sim.h"
#define main echobug_main
#include "echobug.c"
#undef main

static const uint8_t data[] = { 0x1B, 0x3F, 0x26, 0x15 };  // 123 333 212 111

static void idle(int ms) { sim_hold(0, ms); }
static uint8_t key(char c) { return 4 >> (c - '1'); }  // button c's pin (1: PB2, 2: PB1, 3: PB0)
static void type(const char *s) { for (; *s; s++) sim_hold(key(*s), 100), idle(200); }
static void wake(void) { idle(3500); type("1"); idle(1500); }  // the press, then settle and flash
static void to_command(void) { sim_hold(key('3'), 1100); idle(1800); }
static void run(void) { if (!setjmp(sim_done)) echobug_main(); }

static double dur(int i) { return (i + 1 < sim_nlog ? sim_log[i + 1].t : 1e18) - sim_log[i].t; }
static int count(uint8_t s, double ms) {  // times LEDs s were lit for ms (± 5%)
    int n = 0;
    for (int i = 0; i < sim_nlog; i++) n += sim_log[i].s == s && dur(i) > ms * 950 && dur(i) < ms * 1050;
    return n;
}

static void test_startup(void) {
    run();
    assert(sim_sleeps == 1 && sim_nlog == 4);  // dark while settling, then the sweep
    assert(!sim_log[0].s && sim_log[1].s == L && sim_log[2].s == R && !sim_log[3].s);
    assert(count(R, 1000) == 1 && count(L, 1000) == 1);
}

static void test_power_up_press(void) {  // a press in the first sweep skips sleeping
    idle(1500);  // settle, then into the left LED
    type("1");
    idle(2300);
    type("111");
    run();
    assert(!sim_sleeps && notes[0] == 0x15);
}

static void test_wake_command(void) {  // waking by holding 3 goes straight to command mode; tapping it doesn't
    idle(3500);
    type("3");
    idle(2000);  // compose mode
    idle(65000);  // back asleep
    sim_hold(key('3'), 1100);
    idle(2000);
    run();
    assert(sim_sleeps == 2 && count(B, 150) == 3);  // compose mode's flash, then command mode's two
}

static void test_sleep_sweep(void) {  // the sweep replays on every return to sleep, and a press in it wakes
    wake();
    idle(61200);  // compose times out after 60 s, then settles, so this lands in the left LED
    type("1");
    idle(2300);
    type("111");
    run();
    assert(count(L, 1000) == 1 && count(R, 1000) == 1);  // the press cut the left LED short and skipped the right
    assert(sim_sleeps == 1 && notes[0] == 0x15);
}

static void test_compose(void) {
    wake();
    type("123333212");
    idle(70000);
    run();
    assert(!memcmp(notes, data, 3) && notes[3] == EMPTY);
    assert(sim_sleeps == 2);  // back to sleep after 60 s
}

static void test_discard(void) {
    wake();
    type("12");
    idle(6000);
    type("333");
    run();
    assert(notes[0] == 0x3F && notes[1] == EMPTY);
}

static void test_bounce(void) {  // each tap drops out twice for under a tick, as a scratchy switch can
    wake();
    for (const char *s = "123"; *s; s++)
        for (int i = 0; i < 3; i++) sim_hold(key(*s), 40), idle(i < 2 ? 9 : 200);
    run();
    assert(notes[0] == 0x1B && notes[1] == EMPTY);
}

static void test_append(void) {
    memcpy(notes, data, 4);
    wake();
    type("222");
    run();
    assert(!memcmp(notes, data, 4) && notes[4] == 0x3F && notes[5] == 0x2A && notes[6] == EMPTY);  // after a 333
}

static void test_full(void) {
    memset(notes, 0x15, sizeof notes);
    wake();
    type("111");
    idle(8000);
    run();
    assert(count(R, 250) == 10 && count(L, 250) == 10);  // alternating for 5 s
    for (size_t i = 0; i < sizeof notes; i++) assert(notes[i] == 0x15);
}

static void test_hand(void) {
    memcpy(notes, data, 4);
    wake();
    to_command();
    type("12");
    idle(3700);  // settle, flash, then 123 plays once; each tap below lands in a cycle's 1 s pause
    type("1");   // already at the start: flashes L fast
    idle(900);
    type("2");   // 333
    idle(1800);
    type("2");   // 212
    idle(1800);
    type("3");
    idle(3000);
    run();
    assert(count(L, 400) == 2 && count(R, 400) == 2 && count(B, 400) == 4);
    assert(count(R, 520) == 1);  // a 2 merged with the tap seeking to it
    assert(count(B, 150) == 8 && count(L, 50) == 10);  // compose 1, command 2, hand 3, command 2; the beginning
}

static void test_hand_hold(void) {  // holding 1 or 2 goes to the start or end
    memcpy(notes, data, 4);
    wake();
    to_command();
    type("12");
    idle(3700);  // as in test_hand; each hold below starts in a cycle's 1 s pause
    sim_hold(key('2'), 1100);  // to the 333 appended on waking: flashes R fast
    idle(2650);
    sim_hold(key('2'), 1100);  // already at the end: flashes R fast again
    idle(2650);
    sim_hold(key('1'), 1100);  // to 123: flashes L fast
    idle(2650);
    type("3");
    idle(3000);
    run();
    assert(count(R, 1000) == 3 && count(B, 400) == 8);  // the sweep and holds of 2; 123, 333 twice, then 123
    assert(count(L, 1000) == 2);  // the sweep and the hold of 1
    assert(count(B, 150) == 8 && count(R, 50) == 20 && count(L, 50) == 10);  // compose 1, command 2, hand 3, command 2
}

static void test_empty(void) {  // stays in command mode, flashing twice, rather than replaying or wiping
    wake();
    to_command();
    type("12");
    idle(1800);
    type("21");
    idle(1800);
    type("3");
    idle(1800);
    type("11");
    idle(1500);
    type("111");
    run();
    assert(count(B, 150) == 10 && notes[0] == 0x15);  // compose 1 + command 2 × 4 + compose 1
}

// Decodes a quick replay from the LED log, as the camera would, checking every block's checksum.
static int decode(uint8_t *out) {
    int i = 0, n = 0, k = 0;
    while (sim_log[i].s || dur(i) < 4.9e6) i++;  // the 5 s dark lead-in
    uint8_t t[30];
    for (i++; i < sim_nlog; i++) {
        double less = sim_log[i].s ? 50e3 : 0;  // n units last 150n ms dark, 50 ms less lit
        long u = (dur(i) + less + 75e3) / 150e3;
        assert(sim_log[i].s == R || !sim_log[i].s);
        if (u < 4) {
            assert(dur(i) - (u * 150e3 - less) < 5e3 && u * 150e3 - less - dur(i) < 5e3);
            t[k++] = u;
            continue;
        }
        if (!k) return n;  // dark after a last block ending lit
        assert(k % 3 == 0 && k >= 6);
        int sum = 0;
        for (int j = 0; j < k; j += 3) {
            int v = (t[j] - 1) * 9 + (t[j + 1] - 1) * 3 + t[j + 2] - 1;
            if (j < k - 3) sum += v, out[n++] = t[j] << 4 | t[j + 1] << 2 | t[j + 2];
            else assert(sum % 27 == v);
        }
        k = 0;
        if (u > 5) return n;  // dark after the last block
    }
    return n;
}

static void test_quick(void) {
    uint8_t want[21], got[40];
    for (int i = 0; i < 20; i++) want[i] = (i % 3 + 1) << 4 | (i / 3 % 3 + 1) << 2 | (i * 7 % 3 + 1);
    memcpy(notes, want, 20);
    want[20] = 0x3F;  // appended on waking into compose mode, but not again on returning to it
    wake();
    to_command();
    type("21");
    idle(40000);
    type("11");  // back in command mode once done
    idle(1500);
    type("121");  // in compose mode, would store 111
    run();
    for (int i = 0; i < 21; i++) want[i] = tx[val(want[i])];  // as sent
    assert(decode(got) == 21 && !memcmp(got, want, 21) && notes[21] == 0x19);
}

static void test_quick_abort(void) {
    memcpy(notes, data, 4);
    wake();
    to_command();
    type("21");
    idle(2000);
    type("2");  // in the 5 s dark: returns to command mode at once
    idle(1800);
    type("11");
    idle(1500);
    type("121");  // in compose mode, would store 111
    run();
    assert(!memcmp(notes, data, 4) && notes[4] == 0x3F && notes[5] == 0x19);
}

static void test_wipe(void) {
    memcpy(notes, data, 4);
    wake();
    to_command();
    type("3");
    idle(2500);  // settle, then flash
    sim_hold(key('3'), 3100);
    idle(5000);
    run();
    for (size_t i = 0; i < sizeof notes; i++) assert(notes[i] == EMPTY);
    assert(count(B, 30) == 14);  // the strobe, unhidden by the still-held button
}

static void test_wipe_timeout(void) {
    memcpy(notes, data, 4);
    wake();
    to_command();
    type("3");
    idle(9000);  // returns to compose
    type("111");
    run();
    assert(!memcmp(notes, data, 4) && notes[4] == 0x3F && notes[5] == 0x15);
}

static void test_wipe_cancel(void) {
    memcpy(notes, data, 4);
    wake();
    to_command();
    type("3");
    idle(2500);  // settle, then flash
    type("1");   // returns to compose
    idle(1500);
    type("111");
    run();
    assert(!memcmp(notes, data, 4) && notes[4] == 0x3F && notes[5] == 0x15);
}

static void test_feedback(void) {
    wake();
    type("11");  // each trit stays lit until the next, which blinks dark first if the same
    idle(6000);  // discarded: left, then right
    to_command();
    type("2");   // stays lit until the second tap
    idle(500);
    type("1");
    idle(2000);
    run();
    assert(count(0, 70) == 1);  // the blink of dark before the second 1
    assert(count(L, 300) == 1 && count(R, 800) == 1 && count(R, 150) == 1);  // the first 1; 2 in command; scrapped
    assert(count(B, 1000) == 1);  // the held 3 goes dark once it registers, while still held
}

static void test_drive_high_caught(void) {  // the simulator catches a button pin driven high, even briefly
    PORTB |= _BV(PB0);
    DDRB |= _BV(PB0);
    DDRB &= ~_BV(PB0);
}

static bool check(const char *name, void (*f)(void), bool aborts) {
    int status;
    if (!fork()) { if (aborts) close(2); memset(notes, EMPTY, sizeof notes); f(); _exit(0); }
    wait(&status);
    bool ok = aborts ? WIFSIGNALED(status) : WIFEXITED(status) && !WEXITSTATUS(status);
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    return ok;
}
#define T(f) ok &= check(#f, f, f == test_drive_high_caught)

int main(void) {
    bool ok = true;
    T(test_startup);
    T(test_power_up_press);
    T(test_sleep_sweep);
    T(test_wake_command);
    T(test_compose);
    T(test_discard);
    T(test_bounce);
    T(test_append);
    T(test_full);
    T(test_hand);
    T(test_hand_hold);
    T(test_empty);
    T(test_quick);
    T(test_quick_abort);
    T(test_wipe);
    T(test_wipe_timeout);
    T(test_wipe_cancel);
    T(test_feedback);
    T(test_drive_high_caught);
    puts(ok ? "All Echobug tests passed" : "Some Echobug tests FAILED");
    return !ok;
}
