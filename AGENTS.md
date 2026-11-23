# Agent notes

The AVR toolchain isn't installed locally; test and build with podman (inside WSL, if on Windows):

```sh
podman build -t echobug .
podman run --rm -v "$PWD":/src echobug make test all
```
