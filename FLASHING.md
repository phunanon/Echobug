# Compiling and flashing

Works on any Ubuntu machine (including WSL for everything except flashing; to flash from Windows, see the end of step 4).

## 1. Install the toolchain

```sh
sudo apt install make gcc gcc-avr binutils-avr avr-libc avrdude
```

`gcc` is only needed for the tests, `avrdude` only for flashing.

Alternatively, build in a container with only `avrdude` installed locally:

```sh
podman build -t echobug .
podman run --rm -v "$PWD":/src echobug make test all
```

## 2. Test and build

```sh
make test   # runs the FRAM driver and the firmware against a simulated circuit on the host
make        # builds echobug.hex, the firmware
```

`make TARGET=name` builds `name.c` instead of `echobug.c`. The ATtiny85 runs at 1 MHz (each program's `main` divides the fused 8 MHz clock by 8), and the build assumes that.

## 3. Connect a programmer

Program the ATtiny85 **out of its socket**, on a breadboard. Its programming pins are the same pins as the FRAM's lines and power (PB0-PB2), so programming it in the circuit would be unreliable.

| Programmer signal | ATtiny85 leg |
|---|---|
| RESET | 1 |
| GND | 4 |
| MOSI | 5 (PB0) |
| MISO | 6 (PB1) |
| SCK | 7 (PB2) |
| VCC | 8 |

**USBasp** (the default). To flash without `sudo`, allow access to it once:

```sh
echo 'SUBSYSTEM=="usb", ATTR{idVendor}=="16c0", ATTR{idProduct}=="05dc", MODE="0666"' | sudo tee /etc/udev/rules.d/99-usbasp.rules
sudo udevadm control --reload-rules
```

Then unplug the USBasp and plug it back in.

**Arduino as ISP**:
1. Upload the ArduinoISP example sketch to an Uno.
2. Wire D10 → leg 1, D11 → leg 5, D12 → leg 6 and D13 → leg 7, plus 5 V and GND.
3. Put a 10 µF capacitor between the Uno's RESET and GND.
4. Pass `PROG="-c stk500v1 -P /dev/ttyACM0 -b 19200"` to the `make` commands below. You may need `sudo usermod -aG dialout $USER`, then log out and back in.

## 4. Flash

Once per chip, set the fuses. Do this for reused chips too.

```sh
make fuses
```

This runs the chip at 8 MHz until the program divides it to 1 MHz, so programmers with a fixed, fast clock (such as a USBasp with old firmware) still work. It also turns on a brown-out reset at 2.7 V. That's the FRAM's minimum voltage, so the chip resets instead of writing to the FRAM when the battery runs low. Don't change other fuse values: some of them (RSTDISBL, SPIEN) lock out this programming method.

Then flash the self-test first (below), then the firmware:

```sh
make TARGET=selftest flash
make flash
```

### From Windows (USBasp)

Build both `.hex` files as above (`make TARGET=selftest all` builds `selftest.hex`), in WSL or the container. Then, once:
1. With the USBasp plugged in, run [Zadig](https://zadig.akeo.ie): Options → List All Devices, select **USBasp**, choose **libusb-win32** (or **libusbK** if avrdude can't find the USBasp) and click Install.
2. Download the Windows zip from the [avrdude releases](https://github.com/avrdudes/avrdude/releases) and put its folder on your PATH.

Then, in PowerShell, run the same commands `make fuses` and `make flash` would:

```powershell
cd \\wsl.localhost\<distro>\path\to\Echobug
avrdude -c usbasp -B 10 -p t85 -U lfuse:w:0xE2:m -U hfuse:w:0xDD:m -U efuse:w:0xFF:m  # fuses, once per chip
avrdude -c usbasp -B 10 -p t85 -U flash:w:selftest.hex:i
avrdude -c usbasp -B 10 -p t85 -U flash:w:echobug.hex:i
```

A "cannot set sck period" warning means the USBasp's firmware is old; it's harmless once the fuses are set. Before that, a chip at 1 MHz (e.g. with the factory fuses) may not flash: write the fuses first.

## 5. Self-test

Put the chip back in its socket and insert the battery. `selftest.hex` inverts the FRAM's last byte, reads it back, and restores it. Then:
- **left (yellow) LED blinks**: the FRAM works
- **right (red) LED stays lit**: it failed, so check the FRAM wiring

Remove the battery afterwards, because the LED keeps drawing current.
