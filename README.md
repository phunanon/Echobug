**Disclaimer: I, as a human being, only wrote this README, and Claude did the rest over multiple sessions.**

# Echobug

- Device for recording A-Z + space (3-trit information) from your pocket
- Intended for collecting notes throughout a day, then transcribing and wiping them at night.
- Uses three buttons and two LEDs instead of Morse code to be more time insensitive - easier to write and transcribe
- Doesn't need to be powered down

Main components:
- An ATtiny85-20PU (micro-controller chip), storing up to 512 characters in its EEPROM
- Two LEDs (Left yellow, Right red)
- Three push buttons to encode `1`, `2`, `3`
- CR2032 button battery

<img src="images/front.jpg" alt="Front of the board" width="600"><br>
<img src="images/back.jpg" alt="Back of the board" width="600">

![Schematic](images/schematic.svg)

Pocket cheat sheets (print at 70 × 42 mm):

<img src="images/codes.svg" alt="A-Z codes" width="49%"> <img src="images/reminder.svg" alt="Mode reminder" width="49%">

Mode of operation:
- Put battery in the device:
  - Switches to sleep mode
- Sleep mode:
  - One LED turns on then off, then the other turns on then off, for a second each
  - Press any button to enter compose mode, or hold `3` for one second to enter command mode
- Compose mode:
  - LEDs flash once
  - If memory isn't empty and the last triplet in memory wasn't `333`: appends `333` to memory
  - Tap three trits at a time
    - Each trit's LED stays lit until the next tap, which blinks the LEDs dark first if it's the same trit
    - If five seconds have elapsed since the first trit then: the incomplete triplet is discarded, and the left then right LED flash
    - If three trits have been successfully tapped in then: they are immediately stored as a byte, and both LEDs flash
  - Hold `3` for one second to switch to command mode
  - Returns to sleep mode after sixty seconds of inactivity
- Command mode:
  - LEDs flash twice
  - Then (the first tap stays lit until the second):
    - Tap `11` to return to compose mode
    - Tap `12` to enter hand replay mode
    - Tap `21` to enter quick replay mode
    - Tap `3` to enter wipe mode
    - Both LEDs flash twice on an unrecognised command
  - If nothing is stored, entering a replay or wipe mode instead stays in command mode, flashing twice
  - Returns to compose mode after sixty seconds of inactivity
- Hand replay mode:
  - LEDs flash thrice
  - Replays the stored information from the beginning
  - LEDs then play the current triplet at 0.4s bright / 0.1s dark per trit, with a pause of 1s between cycles
    - Tap `1` to seek backwards, or hold `1` for 1s to go to start - flashes L fast for 1s when at the start, before playing the triplet
    - Tap `2` to seek forwards, or hold `2` for 1s to go to end - flashes R fast for 1s when at the end, before playing the triplet
    - Tap `3` to return to command mode
  - Returns to compose mode after sixty seconds of inactivity
- Quick replay mode:
  - After five seconds dark, replays the stored information from the beginning
  - Uses quick flashes of the red LED, with periodic checksums, for automated transcription via a camera (space, then A-F, being quickest)
  - Returns to command mode when the replay is done
  - Pressing any button at any time returns to command mode early
- Wipe mode:
  - LEDs flash four times
  - Hold `3` for three seconds to wipe
  - After a successful wipe, LEDs strobe for three seconds
  - Returns to compose mode when:
    - Any button but `3` is pressed before the wipe
    - No button has been pressed for five seconds
    - The wipe completed successfully
- Memory is full upon write then: the LEDs alternate flashing for five seconds, then the device switches to command mode
- Pressing a button lights its LED (`3`: both) while held, except that once a hold registers, the LEDs go dark until it's released
- Upon switching to a different mode:
  - Before anything, waits until no button has been depressed in the last second

## Licence

[AGPL-3.0-or-later](LICENSE)
