# sote-modern-controls

> [!WARNING]
> Early release (0.2). Tested only on Linux with the Steam version. Not tested yet:
>
> - Windows. It should load from `Sdata/` with no launch options, but nobody has tried it.
> - Other copies of the game (GOG, disc). If the game's code differs, walking while aiming turns itself off and the log says so; the rest may misbehave.
> - Vehicle and ship levels other than stages 1 and 3. They should keep the original controls.
>
> If something breaks:
>
> 1. Delete `Sdata/dinput.dll` to go back to the original game.
> 2. Create an issue in the git repo.
> 3. Write up a bug of what went wrong and how to replicate.
> 4. Paste or upload your log for review (`Sdata/sote-modern-controls.log`).

Modern mouse and keyboard controls for the Steam/PC release of *Star Wars: Shadows of the Empire* (1997). In the original, moving the mouse up and down walks Dash forward and back. This mod fixes that so the mouse turns and aims while WASD moves, like a current third-person game.

It's a drop-in `dinput.dll` that sits between the game and Windows' input library and rewrites the input before the game sees it. To let Dash move while aiming, it also adjusts the game's movement code in memory while it runs. The game's own files are never changed.

> Built with help from Claude Code. 100% vibe coded to get the reverse engineering done. I do not have the skillset, patience, or the time to do it myself. I'm a frontend UX/UI guy, the paste eater family of software engineering. I wanted to play SotE without the mouse moving me forward, and I wanted to be able to aim up and down without pressing a button.

## Controls (on-foot levels)

| Key | Does |
|---|---|
| Mouse left/right | turn |
| W / S | walk forward / back |
| A / D | strafe left / right |
| Right click + mouse up/down | aim up / down |
| Space | jump |
| E | activate |
| Mouse wheel or R | change weapon |
| Q | jetpack (unchanged) |

> [!NOTE]
> Mouse up/down does nothing unless you're aiming. By default you hold right click to aim. To tap it on and off instead, or to aim all the time, set `aim_mode=toggle` or `aim_mode=always` in `sote-modern-controls.ini`. You can walk, strafe and turn while aiming. To keep aiming on Space, set `swap_aim_right_click=0`.

Full controls, settings and how it works: [docs/how-it-works.md](https://github.com/ClarkGH/sote-modern-controls/blob/master/docs/how-it-works.md).

## Status

| Slice | What it does | State |
|---|---|---|
| 1 | Proxy that loads under Proton and logs | Done |
| 2 | Mouse up/down no longer walks Dash during on-foot play; menus and aiming (Space) keep it | Done |
| 3 | W/S walk forward/back | Done |
| 4 | A/D strafe left/right; E activates and the mouse wheel or R changes weapon (the game had those on A and W) | Done |
| 5 | Turn with the mouse while strafing, without jitter | Done |
| 6 | Mouse turn speed setting in the INI (`turn_speed`) | Done |
| 7 | Always aim: mouse up/down aims while walking, without holding the aim key | Done: walk, strafe and turn while aiming (`free_aim`); Space aims non-inverted (`invert_aim`), held, toggled or always on (`aim_mode`) |
| 8 | Vehicle and ship levels: confirm they keep the original controls | In progress: stages 1 and 3 keep the original controls; other levels unchecked |
| 9 | Release: a zip with the DLL, INI and install steps | Done (`make dist`) |
| 10 | Right click aims and Space jumps; the view levels out when you stop aiming | Done (`swap_aim_right_click`) |

Scope: the on-foot, third-person Dash levels. Vehicle and ship levels keep the original controls for now.

Details: [docs/how-it-works.md](docs/how-it-works.md).

## Build

Needs `make`, `gcc` (for tests) and the 32-bit Windows cross-compiler:

```sh
sudo apt install mingw-w64
make test   # helper unit tests, run natively
make        # builds build/dinput.dll
make dist   # builds build/sote-modern-controls-0.2.0.zip (VERSION=x.y.z to change)
```

## Install (Linux, Steam + Proton)

1. Copy `dinput.dll` (from the release zip, or `build/` if you built it) into the game's `Sdata/` folder, next to `Shadows.exe`.
2. In Steam, set the game's launch options to:
   ```
   WINEDLLOVERRIDES="dinput=n,b" %command%
   ```
   This tells Proton to load our DLL first and fall back to its own.
3. Optional: copy `sote-modern-controls.ini` into `Sdata/` too, to change settings (see the comments inside).
4. In the game's controls options, use the **Default** control scheme. The mod sends the keys that scheme expects, so other schemes (like Traditional) break strafing.
5. Play. A log is written to `Sdata/sote-modern-controls.log`.

To uninstall, delete `Sdata/dinput.dll` (and the INI, if you copied it) and clear the launch options.

## Why the PC version and not the N64 one

[SotE-Recomp](https://github.com/GTTeancum/SotE-Recomp) already modernizes the N64 version, but it needs a cartridge ROM. This project targets the version people actually bought on Steam.

## License

[MIT](LICENSE). This covers the mod's code only. *Shadows of the Empire* and its files belong to their owners and are not included.
