# Agent notes

The AVR toolchain isn't installed locally; test and build with podman (inside WSL, if on Windows):

```sh
podman build -t echobug .
podman run --rm -v "$PWD":/src echobug make test all
```

## Wipe "strobe"

The wipe mode's LED effect (`wipe()` in `echobug.c`) is called a strobe in the code, tests and label, but it's just a repeating blink: 30 ms on, 190 ms off, for 3 s after the wipe. That matches how the earlier FRAM version looked on real hardware (~27 ms on, ~190 ms off). That's fine as an effect, but don't assume it produces a true strobe.
