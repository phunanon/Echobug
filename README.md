# Echobug

- Device for recording A-Z + space (3-trit information) from your pocket
- Intended for collecting notes throughout a day, then transcribing and wiping them at night.
- Uses two buttons and two LEDs instead of Morse code to be more time insensitive - easier to write and transcribe
- Doesn't need to be powered down

Main components:
- An ATtiny85-20PU (micro-controller chip)
- A MB85RC256V (FRAM memory chip, breakout board)
- Two LEDs
- Two push buttons to encode `1` (Right), `2` (Left), `3` (Left+Right)
- CR2032 button battery

The buttons and LEDs share the same pins, meaning each button press incidentally turns on the corresponding LED. This is done to save on pins.

Mode of operation:
- Put battery in the device:
  - One LED turns on then off, then the other turns on then off
  - Starts in sleep mode
- Sleep mode:
  - Press any button to enter compose mode
- Compose mode:
  - Waits until no button has been depressed in the last second
  - LEDs flash once
  - Tap three trits at a time
    - If five seconds have elapsed since the first trit then: the incomplete triplet is discarded, and both LEDs flash
    - If three trits have been successfully tapped in then: they are immediately persisted to FRAM as a byte, and one LED flashes
  - Hold `3` for three seconds to switch to command mode
  - Returns to sleep mode after sixty seconds of inactivity
- Command mode:
  - Waits until no button has been depressed in the last second
  - LEDs flash twice
  - Then:
    - Tap `11` to return to compose mode
    - Tap `12` to enter hand replay mode
    - Tap `21` to enter quick replay mode
    - Tap `3` to enter wipe mode
    - Both LEDs flash twice on an unrecognised command
  - Returns to compose mode after sixty seconds of inactivity
- Hand replay mode:
  - Replays the information in FRAM from the beginning
  - To change the LEDs to the next trit in memory:
    - Tap `1` to advance the replay by one trit
    - Tap `2` to advance until after the next `333`
    - Both LEDs blank between each state
    - Returns to command mode after replay is done
  - Tap `3` to return to command mode
  - Returns to compose mode after sixty seconds of inactivity
- Quick replay mode:
  - After five seconds, replays the information in FRAM from the beginning
  - Uses quick flashes, with periodic checksums, for automated transcription via a camera
  - Pressing any button, at any time, returns to compose mode
- Wipe mode:
  - LEDs flash thrice
  - Either you:
    - Hold `3` for five seconds to wipe
    - If no button has been pressed for ten seconds then: returns to compose mode
  - LEDs flash for at least five seconds during and/or after successful wipe
  - Returns to compose mode
- Upon an issue:
  - Failure in reading or writing (including wiping) FRAM then: the LEDs alternate flashing for two seconds
  - FRAM is full upon write then: the LEDs alternate flashing for five seconds
  - Then the device switches to command mode
