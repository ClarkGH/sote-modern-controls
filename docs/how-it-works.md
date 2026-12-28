# How it works

Windows games load system libraries by name. If a file called `dinput.dll` sits next to the game, it can be loaded instead of the real one. Ours loads the real library itself, passes every call through, and changes the input on the way back.

```
Shadows.exe ──► our dinput.dll ──► real dinput.dll (Proton/Windows)
                 │ rewrites mouse/keyboard data
                 ▼
          sote-modern-controls.log
```

## Facts about the game

| Fact | Source |
|---|---|
| The real game is `Sdata/Shadows.exe`; `SOTE.EXE` is the launcher | Steam `installScript.vdf` |
| It imports `DINPUT.dll` and calls `DirectInputCreateA` | strings in `Shadows.exe` |
| Input choices in the game: joystick, mouse, arrow keys | strings in `Shadows.exe` |
| Asks for DirectInput 5.0 | slice 1 log, 2026-12-27 |
| Reads the mouse both ways every frame: `GetDeviceState` and `GetDeviceData` | slice 1 log |
| Mouse events: offset 0 = X, 4 = Y, 12 = left button (128 down, 0 up) | slice 1 log |
| Mouse is exclusive + foreground (cooperative flags `0x5`) | slice 1 log |
| Polls input about every 66 ms (~15 Hz) | slice 1 log timestamps |
| Keyboard `GetDeviceData` returned 0 events in every sampled frame | slice 1 log; unclear if keys were pressed then |

Because the game reads the mouse both ways, slice 2 drops Y in both paths. The first mouse read under Proton returns what looks like a cursor position (`x=574 y=472`), not a movement; it's harmless.

## Hooking

DirectInput objects are COM objects: each one points to a table of function pointers (a vtable). After the real `DirectInputCreateA` returns, we overwrite `CreateDevice` in that table. When the game creates the mouse or keyboard, we overwrite that device's `GetDeviceState`, `GetDeviceData` and a few setup calls too.

Patching the table in place, instead of wrapping each object, is less code. The catch is that every object sharing the table gets hooked, so the originals are stored per table and devices are told apart by pointer.

## Slices

1. **Log only.** Confirm the proxy loads under Proton and see exactly which calls the game makes.
2. **Drop mouse Y.** Zero vertical mouse movement before the game sees it.
3. **Mouse turning.** Keep mouse X, scale it by a sensitivity setting from an INI file.
4. **WASD.** Try the game's own key rebinding first; remap keys in the proxy only if the menus can't do it.
5. **Mouse aim pitch.** Needs research: if the game has no look-up/down input, it means finding the aim angle in memory.

## Testing

`make test` runs unit tests for the helpers in `src/util.c` natively. The proxy itself is tested by playing and reading the log.
