# sote-modern-controls

Linux only.

Modern mouse and keyboard controls for the Steam/PC release of *Star Wars: Shadows of the Empire* (1997). In the original, moving the mouse up and down walks Dash forward and back. This mod fixes that so the mouse turns and aims while WASD moves, like a current third-person game.

It's a drop-in `dinput.dll` that sits between the game and Windows' input library and rewrites the input before the game sees it. The game's own files are never changed.

> Built with help from Claude Code (Anthropic's AI coding assistant). Clark directs and reviews; Claude writes most of the code.

## Status

| Slice | What it does | State |
|---|---|---|
| 1 | Pass-through proxy that logs how the game reads input | Done, works under Proton |
| 2 | Drop mouse Y (no more mouse-walking) | Built, waiting on in-game test |
| 3 | Mouse X turns, sensitivity in an INI | Planned |
| 4 | WASD movement | Planned |
| 5 | Mouse Y aims up and down | Needs research |

Details: [docs/how-it-works.md](docs/how-it-works.md).

## Build

Needs `make`, `gcc` (for tests) and the 32-bit Windows cross-compiler:

```sh
sudo apt install mingw-w64
make test   # helper unit tests, runs natively
make        # builds build/dinput.dll
```

## Install (Linux, Steam + Proton)

1. Copy `build/dinput.dll` into the game's `Sdata/` folder, next to `Shadows.exe`.
2. In Steam, set the game's launch options to:
   ```
   WINEDLLOVERRIDES="dinput=n,b" %command%
   ```
   This tells Proton to load our DLL first and fall back to its own.
3. Play. A log is written to `Sdata/sote-modern-controls.log`.

To uninstall, delete `Sdata/dinput.dll` and clear the launch options.

## Why the PC version and not the N64 one

[SotE-Recomp](https://github.com/GTTeancum/SotE-Recomp) already modernizes the N64 version, but it needs a cartridge ROM. This project targets the version people actually bought on Steam.

## License

[MIT](LICENSE). This covers the mod's code only. *Shadows of the Empire* and its files belong to their owners and are not included.
