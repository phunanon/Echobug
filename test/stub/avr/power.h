// Host stand-in for <avr/power.h>: the simulator has no clock prescaler.
#pragma once
#define clock_prescale_set(div)
