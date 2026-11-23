// Host stand-in for <avr/sleep.h>: sleeping skips the simulator's clock to the next button press.
#pragma once
void sim_sleep(void);
#define SLEEP_MODE_PWR_DOWN 2
#define set_sleep_mode(m)
#define sleep_enable()
#define sleep_disable()
#define sleep_bod_disable()
#define sleep_cpu() sim_sleep()
