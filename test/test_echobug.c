// Runs the firmware against the simulator (test/sim.c), which asserts throughout that a button pin is
// never driven high. Each test runs in its own process, so the firmware starts fresh as on power-up.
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
static void type(const char *s) { for (; *s; s++) sim_hold((*s - '0') << 3, 100), idle(200); }
static void wake(void) { idle(3500); type("1"); idle(1500); }  // the press, then settle and flash
static void to_command(void) { sim_hold(B, 2100); idle(1800); }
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

static void test_power_up_press(void) {  // a press in the first sweep still powers the FRAM up
    idle(1500);  // settle, then into the left LED
    sim_hold(L, 100);
    idle(2500);
    type("111");
    run();
    assert(!sim_sleeps && sim_mem[0] == 0x15);
}

static void test_sleep_sweep(void) {  // the sweep replays on every return to sleep, and a press in it wakes
    wake();
    idle(61200);  // compose times out after 60 s, then settles, so this lands in the left LED
    sim_hold(L, 100);
    idle(2500);
    type("111");
    run();
    assert(count(L, 1000) == 2 && count(R, 1000) == 1);  // the press skipped the right LED
    assert(sim_sleeps == 1 && sim_mem[0] == 0x15);
}

static void test_compose(void) {
    wake();
    type("123333212");
    idle(70000);
    run();
    assert(!memcmp(sim_mem, data, 3) && !sim_mem[3]);
    assert(sim_sleeps == 2);  // back to sleep after 60 s
}

static void test_discard(void) {
    wake();
    type("12");
    idle(6000);
    type("333");
    run();
    assert(sim_mem[0] == 0x3F && !sim_mem[1]);
}

static void test_bounce(void) {  // each tap drops out twice for under a tick, as a scratchy switch can
    wake();
    for (const char *s = "123"; *s; s++)
        for (int i = 0; i < 3; i++) sim_hold((*s - '0') << 3, 40), idle(i < 2 ? 9 : 200);
    run();
    assert(sim_mem[0] == 0x1B && !sim_mem[1]);
}

static void test_append(void) {
    memcpy(sim_mem, data, 4);
    wake();
    type("222");
    run();
    assert(!memcmp(sim_mem, data, 4) && sim_mem[4] == 0x2A && !sim_mem[5]);
}

static void test_full(void) {
    memset(sim_mem, 0x15, 0x8000);
    wake();
    type("111");
    idle(8000);
    run();
    assert(count(R, 250) == 10 && count(L, 250) == 10);  // alternating for 5 s
    for (int i = 0; i < 0x8000; i++) assert(sim_mem[i] == 0x15);
}

static void test_dead_fram(void) {
    sim_dead = true;
    wake();
    idle(5000);
    run();
    assert(count(R, 250) == 4 && count(L, 250) == 4);  // alternating for 2 s
}

static void test_hand(void) {
    memcpy(sim_mem, data, 4);
    wake();
    to_command();
    type("12");
    idle(1500);  // settle, then flash
    for (const char *t = "1213"; *t; t++) idle(500), sim_hold((*t - '0') << 3, 100), idle(200);
    idle(3000);
    run();
    uint8_t shown[8], n = 0;  // LED states held while waiting for a tap
    for (int i = 4; i < sim_nlog; i++) if (sim_log[i].s && dur(i) > 300e3) shown[n++] = sim_log[i].s;  // after the sweep
    assert(n == 4 && shown[0] == L && shown[1] == R && shown[2] == R && shown[3] == L);  // 1, 2, skip to 2, 1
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
    assert(count(B, 150) == 10 && sim_mem[0] == 0x15);  // compose 1 + command 2 × 4 + compose 1
}

// Decodes a quick replay from the LED log, as the camera would, checking every block's checksum.
static int decode(uint8_t *out) {
    int i = 0, n = 0, k = 0;
    while (sim_log[i].s || dur(i) < 4.9e6) i++;  // the 5 s dark lead-in
    uint8_t t[30];
    for (i++; i < sim_nlog; i++) {
        long u = (dur(i) + 75e3) / 150e3;  // in 150 ms units
        assert(sim_log[i].s == B || !sim_log[i].s);
        if (u < 4) {
            assert(dur(i) - u * 150e3 < 5e3 && u * 150e3 - dur(i) < 5e3);
            t[k++] = u;
            continue;
        }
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
    uint8_t want[20], got[40];
    for (int i = 0; i < 20; i++) want[i] = (i % 3 + 1) << 4 | (i / 3 % 3 + 1) << 2 | (i * 7 % 3 + 1);
    memcpy(sim_mem, want, 20);
    wake();
    to_command();
    type("21");
    idle(40000);
    type("11");  // back in command mode once done
    idle(1500);
    type("121");  // in compose mode, would store 111
    run();
    assert(decode(got) == 20 && !memcmp(got, want, 20) && sim_mem[20] == 0x19);
}

static void test_quick_abort(void) {
    memcpy(sim_mem, data, 4);
    wake();
    to_command();
    type("21");
    idle(6000);
    type("2");  // returns to command mode
    idle(1800);
    type("11");
    idle(1500);
    type("121");  // in compose mode, would store 111
    run();
    assert(!memcmp(sim_mem, data, 4) && sim_mem[4] == 0x19);
}

static void test_wipe(void) {
    memcpy(sim_mem, data, 4);
    wake();
    to_command();
    type("3");
    idle(2500);  // settle, then flash
    sim_hold(B, 3100);
    idle(25000);
    run();
    for (int i = 0; i < 0x8000; i++) assert(!sim_mem[i]);
    int strobes = 0;
    for (int i = 0; i < sim_nlog; i++) strobes += sim_log[i].s == B && dur(i) < 200e3;
    assert(strobes > 100);
}

static void test_wipe_timeout(void) {
    memcpy(sim_mem, data, 4);
    wake();
    to_command();
    type("3");
    idle(9000);  // returns to compose
    type("111");
    run();
    assert(!memcmp(sim_mem, data, 4) && sim_mem[4] == 0x15);
}

static void test_drive_high_caught(void) {  // the simulator catches a button pin driven high, even briefly
    DDRB |= R;
    PORTB |= R;
    DDRB &= ~R;
}

static bool check(const char *name, void (*f)(void), bool aborts) {
    int status;
    if (!fork()) { if (aborts) close(2); f(); _exit(0); }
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
    T(test_compose);
    T(test_discard);
    T(test_bounce);
    T(test_append);
    T(test_full);
    T(test_dead_fram);
    T(test_hand);
    T(test_empty);
    T(test_quick);
    T(test_quick_abort);
    T(test_wipe);
    T(test_wipe_timeout);
    T(test_drive_high_caught);
    puts(ok ? "All Echobug tests passed" : "Some Echobug tests FAILED");
    return !ok;
}
