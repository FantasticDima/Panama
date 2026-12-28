<img width="2172" height="724" alt="Panama-logo" src="https://github.com/user-attachments/assets/1ef692dc-f9c1-4ba3-a6f7-7c7c4f891631" />

# Panama

Panama runs J2ME games and apps on a homebrew Nintendo 3DS. It uses the Nano
Java runtime in `vendor/nano-java` and accepts MIDlet `.jar` files.

![Panama's top screen with a MIDlet icon and details, alongside the touch-screen library](docs/previews/Panama-library.png)

*Desktop previews rendered with Panama's 3DS UI and sample library entries.*

## Install

Download the [latest release](https://github.com/FantasticDima/Panama/releases/latest)
and choose one:

- **Homebrew Launcher:** copy [Panama.3dsx](output/Panama.3dsx) and
  [Panama.smdh](output/Panama.smdh) to `sdmc:/3ds/`.
- **HOME Menu:** install [Panama.cia](output/Panama.cia) with your usual CIA
  installer. Select the coffee cup icon to see the banner and hear the jingle.

Put game jars in `sdmc:/3ds/j2me/apps/`. A jar with a complete manifest works
on its own. If a game came with a `.jad` descriptor, copy it beside the jar.
Panama matches the local filename in `MIDlet-Jar-URL` or the same base name
(`Game.jad` and `Game.jar`). Descriptor properties override the manifest.
Panama saves record stores under `sdmc:/3ds/j2me/rms/`.

## ForgeMark

How does your 3DS compare to a Nokia N70? [ForgeMark.jar](https://github.com/FantasticDima/Panama/releases/latest/download/ForgeMark.jar)
is a standalone J2ME benchmark built for both. Run the same 18 graphics,
CPU and memory tests on each, or leave the furry torus spinning in **Stress
Lab** to see how the frame rate holds up.

- **Panama:** drop `ForgeMark.jar` in `sdmc:/3ds/j2me/apps/` and press **START**.
- **Nokia N70:** transfer the jar and [ForgeMark.jad](output/ForgeMark/ForgeMark.jad)
  to the same folder and open the `.jad` to install.

Select **Quick Run** for a 21-second test or **Full Suite** to compare scores.
Use **5** on the Nokia or **A** on the 3DS to start.

## Prism

To try out 3D, put [Prism.jar](https://github.com/FantasticDima/Panama/releases/latest/download/Prism.jar)
in `sdmc:/3ds/j2me/apps/`. It loads a compressed `.m3g` scene and draws a
spinning checkerboard cube. Press **A** to stop or restart the spin.
The frame counter runs either way.

## Using Panama

The bottom screen lists games and publishers. The top screen shows the
selected game's details, PNG icon when available, and MIDlets. Tap a game to
select it and tap again to play. If a jar contains more than one MIDlet,
Panama lets you choose which one to start.

The library no longer stops at 64 games. Use **Up/Down** to scroll, **L/R**
to skip 10 games or **Left/Right** to skip 100. Press **A** to play, **X**
for settings, **START** to rescan the folder and **B** to exit.

In a game, use the D-pad or Circle Pad for directions, **A** for
fire, **START** and **B** for the left and right soft keys, **X** for `5`,
**Y** for `0`, and **L**/**R** for `*`/`#`.

The touch screen starts in **keypad** mode. For touch-driven games, press
**SELECT**, then **L** to switch to **pointer** mode. The bottom screen
mirrors the game so you can tap and drag directly, even when rotated.
In the pause menu, **X** toggles rotation, **Y** toggles FPS, **A** resumes
and **B** returns to the launcher.

Turn on FPS, resume for a few seconds, then press **SELECT**
again to see average milliseconds per frame. **Video** covers screen output,
**DSP** audio mixing, **Sync** display waits and **Idle** sleep time.
**Game** is the remaining time, including Java and software drawing.

If a game freezes but **SELECT** still works, turn on FPS and press **R**
in the pause menu. This saves the Java thread stacks and free heap space
to `sdmc:/3ds/j2me/threads.txt`. Attach it to your bug report.

<img src="docs/previews/Panama-keypad.png" width="320" alt="Phone keypad with a sample Wi-Fi connection and FPS display">

## Button mapping

Panama saves a separate layout for each game. Press **X** twice in the
library, or **SELECT** then **START** while playing.

![Pause menu, default controls, a custom layout and the sideways preset](docs/previews/Panama-v1.9-controls.png)

Use **Up/Down** to pick a button or a D-pad or Circle Pad direction.
Use **Left/Right** to assign a phone key or disable the input. **SELECT**
always opens the pause menu.

Press **X** for the sideways preset. ABXY control movement and the D-pad
takes over the usual ABXY actions. **Auto** directions follow screen
rotation; directions you assign stay fixed.

Press **A** to reset one button or **Y** to reset them all. Press **B** to
go back. If you opened the editor from the library, press **B** again to
save and leave settings.

## Per-game settings

Press **X** in the library. Use **Left/Right** to change a value, **Y** to
restore defaults, and **B** to save and go back. You can also edit
`Game.jar.ini` beside the jar.

```ini
width=240
height=320
rotate=auto
sharp=1
fps=0
sync=0
volume=80
pointer=0
stereo=0
font_scale=100
image_scale=100
room=0
```

- `width` and `height` set the phone resolution. `rotate=auto` turns portrait
  games clockwise; `on` and `off` force the choice. Directions follow rotation.
- **Scaling** defaults to **Sharp** (`sharp=1`). It keeps pixels evenly sized
  when the game fits and filters larger screens to keep small text readable.
  If a game looks too small, try **Fit** (`sharp=0`).
- `fps=1` shows the frame rate. `volume` ranges from 0 to 100.
- **Frame pacing** defaults to **Auto** (`sync=0`). Panama can start the next
  game update while the screen refreshes. If a game runs too fast or its
  timing feels off, try **Classic** (`sync=1`) for the v1.4 timing.
- `pointer=1` starts with the touch mirror instead of the keypad.
- `stereo=1` lets the 3D slider move the entire flat canvas in depth on
  stereoscopic models. Individual sprites stay on the same plane.
- `font_scale` and `image_scale` adjust bitmap fonts and decoded PNGs
  independently, from 50% to 200%. Keep PNGs at 100% for games that use
  fixed sprite or tile coordinates.

## Two-player Wi-Fi rooms

1. Connect both consoles to the same Wi-Fi network.
2. Select the same game on each console, press **X**, and set **Wi-Fi room**
   to the same number from 1 to 99. Room `0` disables networking by default.
3. Launch the game on both consoles. When the bottom screen shows
   **Connected**, use the game's own host and join controls.

Panama emulates a subset of Bluetooth serial connections (`btspp://`) and
SMS text and binary messages (`sms://`) between two Panama instances. It
doesn't pair with Bluetooth devices or send cellular messages. Rooms use
local broadcast discovery and unencrypted traffic, so use a trusted network
that allows devices to communicate with each other.

## Compatibility

If a game stops with a Java error, check `sdmc:/3ds/j2me/last-error.txt`.
Panama keeps the last 16 KiB of console output for that launch. Copy the
file before another failure replaces it.

- **3D games:** Panama can now load static `.m3g` scenes packed inside a jar,
  including compressed scenes. It supports cameras, vertex lighting, fog,
  transparency and one texture per mesh part. The 3D slider is optional.
  JSR-184 support is still experimental. Games that need animation tracks,
  skinned meshes, external references or multiple textures can still fail.
- **Files:** basic JSR-75 `FileConnection` operations use a virtual
  `file:///root/` volume backed by Panama's storage, separate from the SD
  card's actual root.
- **Camera:** `capture://video` and `capture://image` support 320×240 PNG
  snapshots from the outer camera. There is no live viewfinder or recording.
- **Analog input:** applications written for Panama can read raw Circle Pad
  axes through `nanojava.Analog`. Games get arrow keys by default.

The host tests cover the runtime, file operations and Wi-Fi loopback.
Camera capture, stereoscopic depth and two-console play still need testing
on physical hardware.

## Build

Build from the project root in the devkitPro MSYS2 shell. You need devkitPro
with devkitARM and libctru, plus JDK 8 for compiling the Java class library.
The build script currently expects JDK 8 at
`C:\Program Files\Eclipse Adoptium\jdk-8.0.504.1-hotspot`; edit the `PATH`
line in `scripts/build-3ds.sh` if yours is elsewhere.

```sh
sh scripts/fetch-tools.sh   # optional, once for CIA packaging
sh scripts/build-3ds.sh
```

The script builds `output/Panama.3dsx` and `output/Panama.smdh`. It also
builds `output/Panama.cia` when `makerom` and `bannertool` are available on
`PATH` or in a supported `tools` subfolder; without them, the `.3dsx` build
still completes. The CIA icon and banner sources are in
`vendor/nano-java/platform/3ds/cia/`. To regenerate the artwork and two-note
coffee-bell jingle, run `python3 scripts/make-art.py`.

The Nano Java host test suite can be run with:

```sh
sh scripts/nj-host-test.sh  # runtime, file access and sample MIDlets
sh scripts/test-lan.sh      # serial discovery, streams and messages on loopback
python3 test/launcher_scan.py     # 1,200 jars, JAD matching and rescanning
python3 test/launcher_scaling.py  # rotation and scaling
```

## Project layout

- `vendor/nano-java/` contains the portable VM, class library, and audio
  runtime.
- `vendor/nano-java/platform/3ds/` contains the 3DS launcher, UI, input,
  display, storage, camera, Wi-Fi and audio layers.
- `scripts/build-3ds.sh` builds the 3DS app; `scripts/make-art.py` creates its
  icon and banner artwork.
- `output/` contains the ready-to-use 3DS packages.

Panama is a homebrew app and does not include games. Some MIDlets may need a
different screen size or use APIs the runtime does not yet provide.

AI has helped with this months-long project. GitHub Copilot was used only
to speed up repository commits.
