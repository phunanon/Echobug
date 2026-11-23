// The simulator's interface for tests (see sim.c).
#pragma once
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>

struct sim_led { double t; uint8_t s; };  // from time t (µs), the firmware lights LEDs s (PB3/PB4 bits)
extern uint8_t sim_mem[0x8000];
extern bool sim_dead;                     // the FRAM never powers up
extern int sim_sleeps, sim_nlog;
extern struct sim_led sim_log[];
extern jmp_buf sim_done;                  // longjmp'd to once the button script is over
void sim_hold(uint8_t b, int ms);         // appends to the button script: hold buttons b for ms
