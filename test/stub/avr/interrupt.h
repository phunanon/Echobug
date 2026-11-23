// Host stand-in for <avr/interrupt.h>.
#pragma once
#define sei()
#define cli()
#define EMPTY_INTERRUPT(v) void v(void) {}
