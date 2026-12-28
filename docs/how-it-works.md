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
| Mouse up/down | walks Dash forward/back | ignored, unless Space (aim) is held |
| Mouse up/down while holding Space | aims down/up (inverted) | aims up/down (`invert_aim`) |
| W / S | W changes weapon | forward / back (sent as the up/down arrows) |
| Mouse wheel / R | — | weapon change (a quick tap of W) |
| A / D | A activates; A + mouse strafes | strafe left / right (sent as A held + the left/right arrow) |
| E | — | activate (a quick tap of A, since A/D now strafe and holding A is the strafe modifier) |
| Mouse left/right while strafing | strafes | turns ([how](#turning-while-strafing)) |
| Menus | mouse works | unchanged |

The game uses the same mouse movement for menus and walking. The DLL tells them apart by reading two game values: a mode that is 8 during on-foot play (`gameplay_flag`, `gameplay_value`), and the kind of level, 12 for on-foot levels (`level_flag`, `level_value`). The second is needed because some vehicle levels also read mode 8, even in their menus. Menus and vehicle levels keep the original controls.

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
| `mouse` | `aim_key` | `SPACE` | Holding it lets mouse up/down through, for aiming (A–Z, 0–9 or `SPACE`) |
| `mouse` | `invert_aim` | `1` | Flips aiming so mouse up aims up; `0` keeps the game's inverted aim |
| `mouse` | `gameplay_flag` | `0x766D4C` | Game value that identifies on-foot play |
| `mouse` | `gameplay_value` | `8` | What that value reads during on-foot play |
| `mouse` | `level_flag` | `0x766D38` | Game value for the kind of level |
| `mouse` | `level_value` | `12` | What that value reads in on-foot levels |
| `mouse` | `strafe_heading` | `0x100177CC` | Dash's heading while strafing, in the game's `data04.dll` |
| `mouse` | `turn_speed` | `1` | Mouse turn speed on foot, normal and strafing (`2` = twice as fast, up to `10`) |
| `mouse` | `strafe_turn_scale` | `0.06` | Degrees of turn per unit of mouse movement while strafing |
| `keys` | `wasd` | `1` | `0` turns off the W/A/S/D, E, R and mouse wheel mapping |

If `gameplay_flag` can't be read safely, the DLL drops mouse Y everywhere instead of guessing.

## Turning while strafing

Holding A switches the game's mouse from turning to moving, so the game can't strafe and turn at once. While strafing, Dash faces the heading saved when the strafe began (`strafe_heading`, 0–360 degrees). While A/D are held, the DLL keeps A held and turns Dash itself: it moves your mouse left/right into that saved heading and hides the movement from the game, so it doesn't strafe with it too. `strafe_turn_scale` makes this match normal turning; `turn_speed` scales both.

Dash's on-screen angle can't be used for this: the game rebuilds it from the saved heading every frame. The DLL only writes the heading if the memory is there and still holds a plausible heading, and only during on-foot play.

An earlier version alternated strafe and turn frames instead. It worked but flickered, because releasing A ~30 times a second keeps dropping the game out of strafe mode.

## Slices

The plan and its status live in the [README](../README.md#status).

## Testing

`make test` runs the C helper tests (`src/util.c`) natively. The DLL itself is tested by playing and reading the log.
