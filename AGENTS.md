# Agent notes

The AVR toolchain isn't installed locally; test and build with podman (inside WSL, if on Windows):

```sh
podman build -t echobug .
podman run --rm -v "$PWD":/src echobug make test all
```

## Wipe "strobe"

The wipe mode's LED effect (`wipe()` in `echobug.c`, lit 1 chunk in 8) is called a strobe in the code, tests and label, but on real hardware it doesn't actually look like a strobe: it's just a repeating blink, ~27 ms on and ~190 ms off (a full wipe of 1024 chunks took ~27.5 s, so ~27 ms per chunk). That's fine as an effect, but don't assume the current approach produces a true strobe.
