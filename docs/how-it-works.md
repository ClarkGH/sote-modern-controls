# How it works

Windows games load system libraries by name. If a file called `dinput.dll` sits next to the game, it can be loaded instead of the real one. Ours loads the real library itself, passes every call through, and changes the input on the way back. To let Dash move while aiming it also edits a few spots of the game's movement code in memory ([how](#walking-while-aiming)); the files on disk stay untouched.

```
Shadows.exe ──► our dinput.dll ──► real dinput.dll (Proton/Windows)
                 │ rewrites mouse Y and W/A/S/D,
                 │ lets Dash move while aiming
                 ▼
          sote-modern-controls.log
```

## What it changes

| Input | Original game | With the mod (on-foot levels) |
|---|---|---|
| Mouse left/right | turns Dash | unchanged |
| Mouse up/down | walks Dash forward/back | ignored, unless aiming (right click; held, toggled or always on with `aim_mode`) |
| Mouse up/down while aiming | aims down/up (inverted) | aims up/down (`invert_aim`) |
| Right click | jumps | aims, like Space did (`swap_aim_right_click`) |
| Space | aims | jumps |
| Stop aiming | view keeps its last up/down angle | view levels out |
| W / S | W changes weapon | forward / back, aiming or not ([how](#walking-while-aiming)) |
| Mouse wheel / R | — | weapon change (a quick tap of W) |
| A / D | A activates; A + mouse strafes | strafe left / right, aiming or not (A held as the strafe modifier) |
| E | — | activate (a quick tap of A, since A/D now strafe and holding A is the strafe modifier) |
| Mouse left/right while strafing | strafes | turns ([how](#turning-while-strafing)) |
| Mouse left/right while aiming | turns Dash's head | turns Dash |
| Menus | mouse works | unchanged |

The game uses the same mouse movement for menus and walking. The DLL tells them apart by reading two game values: a mode that is 8 during on-foot play (`gameplay_flag`, `gameplay_value`), and the kind of level, 12 for on-foot levels (`level_flag`, `level_value`). The second is needed because some vehicle levels also read mode 8, even in their menus. Menus and vehicle levels keep the original controls.

## Hooking

DirectInput objects are COM objects: each one points to a table of function pointers (a vtable). After the real `DirectInputCreateA` returns, we overwrite `CreateDevice` in that table. When the game creates the mouse and keyboard, we overwrite `GetDeviceState` (where mouse Y is dropped), `GetDeviceData` (where keys and mouse buttons are rewritten) and a few setup calls that only log.

Patching the table in place, instead of wrapping each object, is less code. The catch is that every object sharing the table gets hooked, so the originals are stored per table and devices are told apart by pointer.

The game reads keys as buffered DirectInput events, each carrying a scan code. In the original mouse scheme A is a "strafe while held" key, and A + left/right arrow strafes. So during on-foot play the DLL rewrites:

- W / S into the up / down arrows.
- A into "A held + left arrow" and D into "A held + right arrow". A stays held while either is down.

With `free_aim` on (the default), the arrows are left out: W/S/A/D reach the game's movement code directly ([how](#walking-while-aiming)), and only A is still held as the strafe modifier.

One key event can become two, so extras that don't fit the game's buffer wait for its next read. A key whose press was rewritten also has its release rewritten, even if a menu opened in between, so nothing stays stuck down.

## Settings

`sote-modern-controls.ini`, next to `dinput.dll`. Every setting is optional.

| Section | Key | Default | Meaning |
|---|---|---|---|
| `mouse` | `aim_key` | `SPACE` | Holding it lets mouse up/down through, for aiming (A–Z, 0–9 or `SPACE`) |
| `mouse` | `swap_aim_right_click` | `1` | During on-foot play, right click aims and the aim key jumps (right click's original action). `0` keeps aiming on the aim key ([how](#aim-and-jump-swap)) |
| `mouse` | `invert_aim` | `1` | Flips aiming so mouse up aims up; `0` keeps the game's inverted aim |
| `mouse` | `aim_mode` | `hold` | `hold` aims while the aim key is held; `toggle` taps it on and off; `always` aims all through on-foot play. Leaving on-foot play (menus, pause) stops aiming, so the key never sticks in a menu |
| `mouse` | `free_aim` | `1` | Walk, strafe and turn while aiming ([how](#walking-while-aiming)); `0` keeps the game rooting Dash while aiming |
| `mouse` | `aim_turn_scale` | `0.05` | How fast mouse left/right turns Dash while aiming; `turn_speed` scales it too |
| `mouse` | `gameplay_flag` | `0x766D4C` | Game value that identifies on-foot play |
| `mouse` | `gameplay_value` | `8` | What that value reads during on-foot play |
| `mouse` | `level_flag` | `0x766D38` | Game value for the kind of level |
| `mouse` | `level_value` | `12` | What that value reads in on-foot levels |
| `mouse` | `player_pointer` | `0x8A5F8C` | Where the game keeps its pointer to Dash |
| `mouse` | `heading_offset` | `0x14` | Where Dash's heading sits inside him (0–360 degrees) |
| `mouse` | `turn_speed` | `1` | Mouse turn speed on foot, normal and strafing (`2` = twice as fast, up to `10`) |
| `mouse` | `strafe_turn_scale` | `0.06` | Degrees of turn per unit of mouse movement while strafing |
| `keys` | `wasd` | `1` | `0` turns off the W/A/S/D, E, R and mouse wheel mapping |

If `gameplay_flag` can't be read safely, the DLL drops mouse Y everywhere instead of guessing.

## Turning while strafing

Holding A switches the game's mouse from turning to moving, so the game can't strafe and turn at once. While strafing, Dash keeps facing his current heading. While A/D are held, the DLL keeps A held and turns Dash itself: it moves your mouse left/right into that saved heading and hides the movement from the game, so it doesn't strafe with it too. `strafe_turn_scale` makes this match normal turning; `turn_speed` scales both.

Dash's on-screen angle can't be used for this: the game rebuilds it from the saved heading every frame. Each level stores Dash in a different spot, so the DLL finds him through the game's own pointer every frame (`player_pointer`, `heading_offset`) instead of using one fixed address. It only writes the heading if the memory is there and still holds a plausible heading, and only during on-foot play.

An earlier version alternated strafe and turn frames instead. It worked but flickered, because releasing A ~30 times a second keeps dropping the game out of strafe mode.

## Walking while aiming

The game stops Dash in place while you aim, and sends mouse left/right to his head. That can't be changed from the input side alone: the PC version drives the game through one virtual N64 stick, and aiming takes over that stick. So the first time on-foot play starts, the DLL makes a few small changes to the game's movement code in memory (nothing on disk changes):

- Walking and strafing read values the DLL sets from W/S/A/D, instead of the stick. Mouse up/down then only aims.
- The checks that stop Dash while aiming are skipped.
- While aiming, mouse left/right turns Dash through the same values, and the game doesn't see it, so his head stays forward.

The values are scaled so walking and strafing match the game's original keyboard speeds. With the change in, W/S/A/D no longer press the arrow keys: in aim mode the arrows moved the aim.

Every spot is checked against the expected code first. If any differs (another version of the game, say), nothing is changed, the log says so, and the mod falls back to the arrow keys.

The game only updates Dash's up/down look while aiming, so after aiming he'd keep staring up or down. When aim turns off, the DLL sets the game's look values back to level. It keeps doing so for the frame or two until the game sees aim off too.

## Aim and jump swap

The game reads right click twice: in the polled mouse state and as buffered mouse events. During on-foot play the DLL:

- hides real right clicks in both, and sends the game the aim key while right click is held (or toggles aim, with `aim_mode=toggle`);
- hides the aim key and reports the right button as held while it's down, so the game jumps.

Menus and vehicle levels see both as they are. Leaving on-foot play releases anything the DLL was holding, so nothing sticks.

## Slices

The plan and its status live in the [README](../README.md#status).

## Testing

`make test` runs the C helper tests (`src/util.c`) natively. The DLL itself is tested by playing and reading the log.
