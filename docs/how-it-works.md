# How it works

Windows games load system libraries by name. If a file called `dinput.dll` sits next to the game, it can be loaded instead of the real one. Ours loads the real library itself, passes every call through, and changes the input on the way back.

```
Shadows.exe ──► our dinput.dll ──► real dinput.dll (Proton/Windows)
                 │ rewrites mouse Y and W/A/S/D
                 ▼
          sote-modern-controls.log
```

## What it changes

| Input | Original game | With the mod (on-foot levels) |
|---|---|---|
| Mouse left/right | turns Dash | unchanged |
| Mouse up/down | walks Dash forward/back | ignored, unless V (aim) is held |
| Mouse up/down while holding V | aims up/down | unchanged |
| W / S | — | forward / back (sent as the up/down arrows) |
| A / D | A + mouse strafes | strafe left / right (sent as A held + the left/right arrow) |
| Menus | mouse works | unchanged |

The game uses the same mouse movement for menus and walking. The DLL tells them apart by reading one game value that is 8 during on-foot play (`gameplay_flag` and `gameplay_value` in the INI), so vehicle levels and menus keep the original controls.

## Hooking

DirectInput objects are COM objects: each one points to a table of function pointers (a vtable). After the real `DirectInputCreateA` returns, we overwrite `CreateDevice` in that table. When the game creates the mouse and keyboard, we overwrite `GetDeviceState` (where mouse Y is dropped), `GetDeviceData` (where keys are rewritten) and a few setup calls that only log.

Patching the table in place, instead of wrapping each object, is less code. The catch is that every object sharing the table gets hooked, so the originals are stored per table and devices are told apart by pointer.

The game reads keys as buffered DirectInput events, each carrying a scan code. In the original mouse scheme A is a "strafe while held" key, and A + left/right arrow strafes. So during on-foot play the DLL rewrites:

- W / S into the up / down arrows.
- A into "A held + left arrow" and D into "A held + right arrow". A stays held while either is down.

One key event can become two, so extras that don't fit the game's buffer wait for its next read. A key whose press was rewritten also has its release rewritten, even if a menu opened in between, so nothing stays stuck down.

## Settings

`sote-modern-controls.ini`, next to `dinput.dll`. Every setting is optional.

| Section | Key | Default | Meaning |
|---|---|---|---|
| `mouse` | `aim_key` | `V` | Holding it lets mouse up/down through, for aiming |
| `mouse` | `gameplay_flag` | `0x766D4C` | Game value that identifies on-foot play |
| `mouse` | `gameplay_value` | `8` | What that value reads during on-foot play |
| `keys` | `wasd` | `1` | `0` turns off the W/A/S/D mapping |

If `gameplay_flag` can't be read safely, the DLL drops mouse Y everywhere instead of guessing.

## Slices

1. **Log only.** Confirm the proxy loads under Proton.
2. **Drop mouse Y during on-foot play unless aiming.** Done.
   - **Later: always aiming.** Hold "aim" for the player so mouse Y always pitches. Depends on whether aim mode still lets Dash walk.
3. **Mouse turning.** Scale mouse X by a sensitivity setting.
4. **WASD.** W/S forward/back via the arrows; A/D strafe via the game's strafe key plus an arrow.
5. **Mouse aim pitch.** Needs research.

## Testing

`make test` runs the C helper tests (`src/util.c`) natively. The DLL itself is tested by playing and reading the log.
