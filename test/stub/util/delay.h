// Host stand-in for <util/delay.h>: delays advance the simulator's clock.
#pragma once
void _delay_us(double us);
#define _delay_ms(ms) _delay_us((ms) * 1000.0)
