// Host stand-in for <avr/io.h>, backed by the simulator in test/sim.c. Every DDRB/PORTB access lets
// the simulator check the pins first, so even a momentary state between two writes is checked.
#pragma once
#include <stdbool.h>
#include <stdint.h>

extern uint8_t sim_ddrb, sim_portb, GIMSK, PCMSK;
uint8_t *sim_reg(uint8_t *r);
uint8_t sim_pinb(void);
#define DDRB (*sim_reg(&sim_ddrb))
#define PORTB (*sim_reg(&sim_portb))
#define PINB sim_pinb()
#define PB0 0
#define PB1 1
#define PB2 2
#define PB3 3
#define PB4 4
#define PCIE 5
#define E2END 511
#define _BV(b) (1 << (b))
