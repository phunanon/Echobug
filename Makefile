TARGET ?= echobug
PROG ?= -c usbasp -B 10
CFLAGS = -std=c11 -Os -Wall -Wextra

all: $(TARGET).hex

%.elf: %.c
	avr-gcc $(CFLAGS) -mmcu=attiny85 -DF_CPU=1000000UL -o $@ $<
	avr-size $@

%.hex: %.elf
	avr-objcopy -O ihex -R .eeprom $< $@

test: test/echobug
	./test/echobug

test/echobug: test/test_echobug.c test/sim.c test/sim.h echobug.c
	cc $(CFLAGS) -Itest/stub -I. -o $@ $< test/sim.c

flash: $(TARGET).hex
	avrdude $(PROG) -p t85 -U flash:w:$<:i

# 8 MHz internal clock, which the firmware divides to 1 MHz (so any ISP speed works); brown-out reset at 1.8 V (protects EEPROM writes); EEPROM kept when flashing
fuses:
	avrdude $(PROG) -p t85 -U lfuse:w:0xE2:m -U hfuse:w:0xD6:m -U efuse:w:0xFF:m

clean:
	rm -f *.elf *.hex test/echobug

.PHONY: all test flash fuses clean
.PRECIOUS: %.elf
