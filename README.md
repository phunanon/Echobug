# Echobug

- Device for recording A-Z + space (3-trit information) from your pocket
- Intended for collecting notes throughout a day, then transcribing and wiping them at night.
- Uses two/three buttons and two LEDs instead of Morse code to be more time insensitive - easier to write and transcribe
- Doesn't need to be powered down

Main components:
- An ATtiny85-20PU (micro-controller chip)
- A MB85RC256V (FRAM memory chip, breakout board)
- Two LEDs (Left yellow, Right red)
- Two push buttons to encode `1` (Left), `2` (Right), `3` (Left+Right)
  - Optionally, join the two buttons together with diodes into a third button for convenience
- CR2032 button battery

The buttons and LEDs share the same pins, meaning each button press incidentally turns on the corresponding LED. This is done to save on pins.

Mode of operation:
- Put battery in the device:
  - Switches to sleep mode
- Sleep mode:
  - One LED turns on then off, then the other turns on then off, for a second each
  - Press any button to enter compose mode
- Compose mode:
  - LEDs flash once
  - Tap three trits at a time
    - If five seconds have elapsed since the first trit then: the incomplete triplet is discarded, and both LEDs flash
    - If three trits have been successfully tapped in then: they are immediately persisted to FRAM as a byte, and one LED flashes
  - Hold `3` for one second to switch to command mode
  - Returns to sleep mode after sixty seconds of inactivity
- Command mode:
  - LEDs flash twice
  - Then:
    - Tap `11` to return to compose mode
    - Tap `12` to enter hand replay mode
    - Tap `21` to enter quick replay mode
    - Tap `3` to enter wipe mode
    - Both LEDs flash twice on an unrecognised command
  - If FRAM is empty, entering a replay or wipe mode instead stays in command mode, flashing twice
  - Returns to compose mode after sixty seconds of inactivity
- Hand replay mode:
  - LEDs flash thrice
  - Replays the information in FRAM from the beginning
  - LEDs then play the current triplet at 0.4s bright / 0.1s dark per trit, with a pause of 1s between cycles
    - Tap `1` to seek backwards - flashes thrice if already at the beginning
    - Tap `2` to seek forwards - flashes thrice if at the end
    - Tap `3` to return to command mode
  - Returns to compose mode after sixty seconds of inactivity
- Quick replay mode:
  - After five seconds dark, replays the information in FRAM from the beginning
  - Uses quick flashes, with periodic checksums, for automated transcription via a camera
  - Returns to command mode when the replay is done
  - Pressing any button at any time returns to command mode early
- Wipe mode:
  - LEDs flash four times
  - Either you:
    - Hold `3` for three seconds to wipe
    - If no button has been pressed for five seconds then: returns to compose mode
  - LEDs strobe during and/or after successful wipe, for at least three seconds after `3` was held
  - Returns to compose mode
- Upon an issue:
  - Failure in reading or writing (including wiping) FRAM then: the LEDs alternate flashing for two seconds
  - FRAM is full upon write then: the LEDs alternate flashing for five seconds
  - Then the device switches to command mode
- Upon switching to a different mode:
  - Before anything, waits until no button has been depressed in the last second
