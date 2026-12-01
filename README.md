# Zombieville USA — Nintendo Switch

Play the Android version of **Zombieville USA** (1.1, `com.MikaMobile.ZombievilleUSA`) on a
Nintendo Switch.

This is an unofficial wrapper: it loads the game's own 32-bit ARM Unity libraries (`libmain.so`,
`libunity.so`, `libmono.so` — Unity 4.7.2, Mono, armeabi-v7a) and gives them what they expect from
Android: libc, JNI and the game's Java side, EGL/GLES, sound, saved data and input. It runs in
AArch32 mode on the shared [`android32`](runtime/) runtime, like ZombievilleUSA2_nx, SoulCalibur_nx
and AmateurSurgeon3_nx / AmateurSurgeon4_nx, and is made from the first of those.

> **It ships no game code and no game data.** You supply the APK of a copy you own.
> `.gitignore` excludes `*.apk`, `*.obb`, `lib*.so`, `gamefiles/` and `assets/`, so none of them can
> be committed by accident.

## Features

- **The whole game**, running from its own native libraries on Switch hardware, at 1280×720,
  docked or handheld.
- **Touchscreen** works as on a phone.
- **Controller support for a game that has none.** Every Switch button presses the game's
  on-screen button by touching it, so walking, shooting, weapons and the pause button all work from
  a Pro Controller or the Joy-Cons.
- **Menus on the controller too**: the title screen's main menu, character select, level select
  and options, and the pause screen — even though the game reads nothing but touches there.
- **Aim that follows your character.** The up button rests a finger on the top of the player,
  wherever he is drawn, for shots straight over his head.
- **Doors and vehicles open when you are at them**: near a house or vehicle, that touch moves onto
  the doorway.
- **Right-stick mouse** with an on-screen cursor, for anything the buttons do not cover.
- **Your saves stay on the SD card** in Android's own formats (PlayerPrefs XML), with a
  `config.ini` for the controls.
- **Quit restarts the game** instead of closing the app, and HOME → Close Software still closes it.

## Requirements

- A Switch that runs homebrew (Atmosphère with hbmenu, or an installed title).
- **Zombieville USA 1.1** for Android: the APK of a copy you own. Any file name ending in `.apk`.
- About **120 MB** free on the SD card: the APK, a temporary second copy during setup (about
  50 MB), and the unpacked libraries.

## Install

1. Copy `zombievilleusa_nx.nro` to `sdmc:/switch/zombievilleusa_nx/`.
2. Copy your own **APK** into that same folder, next to the `.nro`.
3. Start the title.

The first launch **renames the APK to `game.apk` and rewrites it with its assets stored** (Unity
reads its data from the APK in place and would otherwise inflate every file at each read), unpacks
the three libraries from it, and lists its Java classes. It needs free space for a second copy of
the APK while it does that. Later launches start the game directly.

### The game folder

Everything lives in `sdmc:/switch/zombievilleusa_nx/`:

| Path | What |
| --- | --- |
| `zombievilleusa_nx.nro` | the launcher (it installs and starts the 32-bit program) |
| `game.apk` | your APK, renamed and rewritten on the first launch |
| `config.ini` | controls, buttons, mouse, debug options — every option explained in the file |
| `data/shared_prefs/` | PlayerPrefs, in Android's own XML format (`<name>.xml`) |
| `data/files/`, `data/cache/` | the game's own files |
| `debug.log` | this launch's log; the previous launch is kept as `debug.prev.log` |
| `crash.log` | written instead, if the game crashes |

A save copied off a phone (`/data/data/com.MikaMobile.ZombievilleUSA/shared_prefs/`) can be
dropped into `data/shared_prefs/`.

## Controls

The touchscreen (handheld) works exactly as on a phone. The game has no controller support of its
own, so a controller presses its on-screen buttons by touching them. The defaults, from
`config.ini`:

```ini
[gamepad]
left  = Left, LStickLeft      ; the arrow buttons that walk
right = Right, LStickRight
red   = Y                     ; the two coloured buttons
green = B, A
pause = Plus                  ; the two-bar pause button, at the top middle
tap_player = Up, LStickUp     ; a touch that follows the player character (see below)
weapon = ZL, X                ; taps the weapon icon at the top left (one tap a press)
character_left = none         ; on the title screen's character select: each press
character_right = none        ; picks the character to the left / right
menu_up   = Up, LStickUp      ; on the game's menus (the title screen's main menu and
menu_down = Down, LStickDown  ; options, the level select, the pause screen): move the
menu_ok   = A                 ; cursor and tap the button it marks; left/right step the
                              ; toggles and Back on the options screen, the two buttons on
                              ; the pause screen, and tap the level select's arrows (Go
                              ; there is still the red button's touch)
[mouse]
enabled = true                ; the right stick moves a cursor over the screen
tap = ZR                      ; Switch buttons that tap at the cursor (hold to drag)
```

A few buttons may be given per action: `red = Y, ZL`. Buttons: `A B X Y L R ZL ZR Plus Minus Up
Down Left Right LStick RStick`, and `LStickLeft` / `LStickRight` / `LStickUp` / `LStickDown` (the
left stick as buttons). `none` leaves one unassigned.

### First, teach it where the on-screen buttons are

The positions in `[buttons]` are a guess. Hold **L + R + Minus**, then touch the game's on-screen
buttons with a finger, one tap each, in this order: **left, right, red, green, pause**. Each tap is
a short rumble; after the last a long rumble, and the positions are saved to `config.ini` and used
at once. The same chord again cancels. Or read the positions from `debug.log` with
`[debug] log_touches = true`.

### Playing

`tap_player` has no place of its own. While it is held, a finger rests on the **top of the player
character** (centred on it) and moves with him every frame — for shots straight up over his head.
The port asks the game itself where he is (`[buttons] track_player = true`).

This game has no object called `Player`: the character is the object his skin is named after —
`hick` for the default one, then `ninja`, `clown`, `gore`, `cop`, `doctor`, `worker` — and only the
real character runs the game's `Playercontrol` script (the character-select models are the same
rigs without it). The port looks for `[buttons] player_object` first (`hick` by default), then for
each of those names in turn, and if none is there, for the two references the game itself keeps
(`AIHelper`'s `playerScript`/`playerTransform`, `Menu Camera`'s `playerScript`/`playerObject`).
`debug.log` names what it found (`[track] the player character: ...`).

Once found, the touch aims at the box the character's animation draws, read in that animation's own
space and put on the screen by the game's camera; that is where he is drawn, so it stays on him
while he walks, while he faces either way, and when he reaches the end of a level and the camera
stops while he keeps going. If that box is empty (the rigs are separate meshes and their clips may
carry no bounds), it aims at the rig's own `head` instead, and failing that at the character's
transform raised a character's height, since that transform is at his feet. `debug.log` says which
of the three a press used (`[track] the tap is on ...`). The lookup starts before the first press
(once a second), so the first press already knows where he is; if he still cannot be found the
touch goes to `[buttons] player_pos` (`0.50, 0.34` by default: about where the top of him is while
the camera follows). `[buttons] player_offset` (`0.000, 0.000` by default) nudges that touch
relative to the top of the character, as a fraction of the screen: a more negative y raises it, x
moves it right.

The game lets the character into a house only when he is close enough: its own check is
`Vector3.Distance` from him to the house's `DoorMarker` child, under 1.5 world units, and under 1.8
for a vehicle, and not while the level is ending. When the up button is held and he is that close
to one of the level's houses or its vehicle, the port puts the touch in the **middle of that
doorway/vehicle** instead of on his head — the place the game's touch has to land to open it
(`[buttons] tap_objects = true`). The houses come from the game's own list of the level
(`Playercontrol.masterHouseList`, filled as it spawns them), so every copy is found, not just the
first of each clone name. Out of reach the touch stays centred on his head as before, and while he
is inside the touch is let go: the game reads any held touch on a control as "leave", which would
play the door a second time. `debug.log` names what it found (`[track] he can enter "house 2": the
tap moves onto it`).

`weapon` taps the game's weapon icon in the top left corner, one tap per press (either ZL or X;
holding the button down does not repeat the tap). Where it is: `[buttons] weapon_pos` (`0.089,
0.129` by default — the middle of the icon). `pause` presses the game's own pause button, the two
bars at the top middle of the screen: `[buttons] pause_pos` (`0.558, 0.083` by default).

### Menus

The title screen's **New Game** screen is the one menu that has no arrows and reads no keys or
sticks at all: it picks the character by tapping one of the seven models standing in a row. So
while that screen is up, `left`/`right` (and the left stick, if they carry it) pick the character
next to the chosen one — one character a press, each press one tap on that character, and at the
first or the last one nothing happens, as there is nothing further that way. `[gamepad]
character_left` and `character_right` (`none` by default) add Switch buttons for the same thing;
buttons given there do nothing else, and left/right still walk everywhere else. The row comes from
the game's own list (`TitleScreenManager.CSTransforms`), the chosen one is the one the game nudged
forward, and the tap goes to the head of the model next to it — inside the collider the game's
touch ray hits. The game reads only the first touch, so this (like the other menu taps) needs to be
the only finger down. `debug.log` says when a press found the screen (`[input] character select:
left, so a tap on the character there at ...`).

The title screen's **main menu** — New Game, Resume, Options, How to Play — is the same kind of
screen: its four buttons are chosen by tapping them, and nothing in the game reads a key or stick
there. While it is up, `[gamepad] menu_up` and `menu_down` (Up and LStickUp / Down and LStickDown by
default) move the cursor one button at a time, up and down, round from the first button to the last
and back, and `menu_ok` (A) taps the button the cursor is on. The cursor is the game's own glow for
a button (`buttonLightA`..`buttonLightD`, which it lights when one is pressed), so the chosen
button is the one lit. Those inputs do nothing else on that screen: up and down do not rest a touch
on the character, and A does not press the green button. A finger on the screen still works as
before, and `debug.log` names the button a press tapped (`[input] menu: a tap on "..." at ...`).

The same keys drive the other screens that are buttons and nothing else: the title screen's
**options screen** (Controls, Difficulty, Lives, Music, Sound, Back) and the **pause screen**
(Resume, Quit). Neither has a glow to spare — the options lights flash the pressed row, and the
music and sound toggles show their own state — so there the chosen button is marked by the arrow
that also draws the mouse cursor (`[mouse] cursor`), just to its left; `menu_ok` taps the button it
marks. The options cursor starts on Controls and the pause cursor on Resume, and `menu_ok` on Quit
saves and starts the title again from the beginning, as the button itself does. Up/down change no
setting while you are only moving the cursor; only a tap does.

On the options screen left/right move the cursor as well: the music and sound toggles and Back are
the only buttons with a neighbour beside them, so those three are stepped round as a row, and the
arrow marks whichever is chosen. Which way is which is taken from where the screen draws them
rather than from their order in the scene — the menu camera looks back along the menu, so the
world's left is the frame's right — so pressing left always goes to the button on the left. The tap
goes to the middle of the button's **collider**, not of its transform, because that is the point
the game's own touch ray hits. Back is the one exception: the game draws its back bar in the
bottom-left corner of the frame rather than where the bar's own object projects (that point lands
on the Lives row), so the arrow and the tap sit on the bar itself, at a fixed fraction of the frame.
The bar is still looked up by its place in the title screen's hierarchy as well as by name, because
the level's own objects carry names like `backButton` too.

On the **pause screen** the two buttons stand side by side, so left/right are its keys: they step
between Resume and Quit, and up/down do nothing there. Quit (a finger or `menu_ok`) saves and then
starts the title again from the beginning instead of closing the app: the game's own
`Application.Quit()` is answered by restarting, the same way the runtime restarts itself for an
update. HOME → Close Software still closes it.

The title screen's **level select** — what the character select opens when there is a record to
continue — is another button-only screen: the level number between a `<` and a `>` button, with Go
on the right. Left/right tap those arrows, one tap a press, and the game steps the level itself (1,
5, 10, 15 and so on). Go needs nothing new: the red button's touch already lands on it
(`[buttons] red_pos`), and that is why the confirm button is not held back on this screen (it is on
the others) — A presses whatever it is assigned to, as it did before, and that touch reaches Go.

While one of those screens is up, the walk buttons (`left`/`right`) are not pressed at all: a touch
resting on them would land on the screen the game is showing and press whatever is under it. They
come back as soon as the game starts, and a finger on the touchscreen still works as before.

### Right-stick mouse

`[mouse] enabled = true` puts a cursor on screen driven by the right stick; `tap` (ZR by default)
taps at the cursor, and holding it drags. It is the sequel's mouse, unchanged, and it is there for
anything the mapped buttons do not cover.

### Older `config.ini` files

An older `config.ini` is upgraded once, the next time the game starts: a value that still holds an
earlier build's default is moved to this build's (the pause position, the weapon icon's position,
the tap's fallback position, `weapon = X` becoming `weapon = ZL, X`, and `player_object = Player`
becoming `hick`), while anything you have edited yourself is kept. `[config] version` in the file
says which format it is (`3`).

## Troubleshooting

- **Nothing happens on the first press / buttons press the wrong place.** The default positions are
  guesses: run learn mode (L + R + Minus, then tap the five buttons) or set `[buttons]` by hand.
- **Plus does not pause, or the weapon button misses.** Those two are positions too
  (`pause_pos`, `weapon_pos`); learn mode sets them.
- **The tap is not on the character.** Read `debug.log` for `[track]` lines: they name the character
  found and the anchor used, or say the game has no usable animation box. `[buttons] player_pos`
  and `player_offset` are the manual override.
- **Quit closes the app instead of restarting the game.** Restarting needs the title to be able to
  relaunch itself: start the game from its **installed icon** (a forwarder) rather than from
  hbmenu. Started from the homebrew menu, the system refuses to relaunch it.
- **Stutter in busy scenes.** The runtime boosts the CPU for long frames; `config.ini`'s `[debug]`
  options can log where the time goes.
- **Something crashes.** `crash.log` (next to `debug.log`) has the fault and the last log lines.
  Both logs are welcome in an issue; they contain no game data, but remove anything you do not want
  to share.

## Building from source

Needs:

- Docker, for the AArch32 toolchain image the runtime's `docker_build.sh` uses.
- [libnx32](https://github.com/aks796/libnx32) 4.12.0 or newer, next to this folder or where
  `DCR_LIBNX32` points.
- Mesa for AArch32 in `./portlibs32/` (`lib/` and `include/`): either
  [mesa32](https://github.com/aks796/mesa32) or
  [mesa-switch32](https://github.com/aks796/mesa-switch32) — see [`runtime/README.md`](runtime/README.md).
- `devkitpro/devkita64` for the launcher.

```sh
./build.sh                                      # zombievilleusa_nx.nsp (the 32-bit program)
launcher/build.sh                               # zombievilleusa_nx.nro (carries the .nsp)
python3 runtime/tools/gen_imports.py --check    # verify source/imports.c
```

`PORT_NPDM_PROGRAM_ID` in the `Makefile` (`0x01000000000010C7`) must be unique among your ports.

## Project layout

| Path | What |
| --- | --- |
| `runtime/` | the android32 runtime (MIT) |
| `source/port_config.h` | name, package, APK rule, the Unity/Mono settings |
| `source/zv1_main.c` | `port_load` / `port_run` |
| `source/zv1_setup_plan.c` | first launch: APK stored, libraries unpacked, class list |
| `source/zv1_loader.c` | maps libmono, libmain, libunity; binds imports; constructors |
| `source/zv1_boot.c` | UnityPlayer's part: NativeLoader, natives, surface, resume/pause, frame loop |
| `source/jit_arena.c`, `dcr_exc_mono.c`, `arm_store_emu.c`, `dcr_sigreturn.S` | the Mono JIT's two-view executable memory, store emulation, SIGSEGV delivery |
| `source/mono_rt.c`, `dcr_offsets.h`, `dcr_patches.c` | Mono hooks: cache flush, GC stop-the-world bridge, exception tracing |
| `source/jni_android.c`, `jni_proxy.c`, `jni_www.c` | the Java side in C |
| `source/dcr_prefs.c` | SharedPreferences (PlayerPrefs) kept in Android's XML |
| `source/dcr_audio.c` | FMOD's Java output device, played through audout |
| `source/dcr_input.c` | touch, controller → on-screen buttons, learn mode, the right-stick mouse |
| `source/zv1_cursor.c` | the mouse cursor, drawn in Unity's GL context before each present |
| `source/zv1_track.c` | the player character's place on screen, read from the game's Mono runtime |
| `source/zv1_shims.c` | imports the runtime lacked (the NativeActivity input functions, isnan...) |
| `source/imports.c` | generated import table (`runtime/tools/gen_imports.py`) |
| `launcher/` | the NRO that installs the 32-bit program |
| `NOTES.md` | the engineering notes: what the game's libraries expect, and why each hook is there |

## Credits

The `.so` loader, the bionic layer and the JNI VM come from the shared
[`android32`](runtime/) runtime, which is the combined work of the ports listed in its README; its
loader derives from the Switch and Vita loader work of Andy Nguyen (TheOfficialFloW) and fgsfds,
ported to 32-bit with reference to [vita2hos](https://github.com/xerpi/vita2hos) by xerpi. libnx is
by the switchbrew authors. Graphics use Mesa (mesa32 or mesa-switch32). The controller mapping,
the tracking tap and this game's hooks are this port's own work, built on the patterns of
ZombievilleUSA2_nx.

## Legal

MIT for this wrapper and the runtime. **Zombieville USA is the property of its owners** (Mika
Mobile); this project contains none of it and ships no game files. You must own the game to use
this. Names of classes, fields and native methods appear in the source only as interface
information. The launcher's icon is a placeholder made for this project.

No game file is in this repository, and `.gitignore` keeps them out: no `*.apk`, `*.obb`,
`lib*.so`, `gamefiles/`, `assets/`, screenshots of the game, or the unpacked APK used for analysis.
