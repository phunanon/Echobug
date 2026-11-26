// Host stand-in for <avr/eeprom.h>: the EEPROM is plain memory.
#pragma once
#define EEMEM
#define eeprom_read_byte(p) (*(p))
#define eeprom_write_byte(p, v) (*(p) = (v))
#define eeprom_update_byte(p, v) (*(p) = (v))
