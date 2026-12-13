<img width="2172" height="724" alt="Panama-logo" src="https://github.com/user-attachments/assets/1ef692dc-f9c1-4ba3-a6f7-7c7c4f891631" />

# Panama

Panama runs J2ME games and apps on a homebrew Nintendo 3DS. It uses the Nano
Java runtime in `vendor/nano-java` and accepts MIDlet `.jar` files.

![Panama's top screen with a MIDlet icon and details, alongside the touch-screen library](docs/previews/Panama-library.png)

*Desktop previews rendered with Panama's 3DS UI and sample library entries.*

## Install

Choose one:

- **Homebrew Launcher:** copy [Panama.3dsx](output/Panama.3dsx) and
  [Panama.smdh](output/Panama.smdh) to `sdmc:/3ds/`.
- **HOME Menu:** install [Panama.cia](output/Panama.cia) with your usual CIA
  installer. Select the coffee cup icon to see the banner and hear the jingle.

Put game jars in `sdmc:/3ds/j2me/apps/`. A jar with a complete manifest works
on its own. If a game came with a `.jad` descriptor, copy it beside the jar.
Panama matches the local filename in `MIDlet-Jar-URL` or the same base name
(`Game.jad` and `Game.jar`). Descriptor properties override the manifest.
Panama saves record stores under `sdmc:/3ds/j2me/rms/`.

## Using Panama

The bottom screen lists games and publishers. The top screen shows the
selected game's details, PNG icon when available, and MIDlets. Tap a game to
select it and tap again to play. Or use the D-pad to select one; **A** runs
it, **X** opens its settings, **START** scans the folder again, and **B**
exits. **L** and **R** move through the list ten entries at a time. If a jar
declares more than one MIDlet, Panama lets you choose which one to start.

In a game, use the D-pad, Circle Pad or C-stick for directions, **A** for
fire, **START** and **B** for the left and right soft keys, **X** for `5`,
**Y** for `0`, and **L**/**R** for `*`/`#`. On supported models, **ZL** and
**ZR** send key codes `-8` and `-10`.

The touch screen starts in **keypad** mode. For touch-driven games, press
**SELECT**, then **L** to switch to **pointer** mode. The bottom screen
mirrors the game so you can tap and drag directly, even when rotated.
In the pause menu, **X** toggles rotation, **Y** toggles FPS, **A** resumes
and **B** returns to the launcher.

<img src="docs/previews/Panama-keypad.png" width="320" alt="Phone keypad with a sample Wi-Fi connection and FPS display">

## Per-game settings

Press **X** in the library. Use **Left/Right** to change a value, **Y** to
restore defaults, and **B** to save and go back. You can also edit
`Game.jar.ini` beside the jar.

![Per-game settings and the pause menu](docs/previews/Panama-options.png)

```ini
width=240
height=320
rotate=auto
fps=0
volume=80
pointer=0
stereo=0
font_scale=100
image_scale=100
room=0
```

- `width` and `height` set the phone resolution. `rotate=auto` turns portrait
  games clockwise; `on` and `off` force the choice. Directions follow rotation.
- `fps=1` shows the frame rate. `volume` ranges from 0 to 100.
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

- **Files:** basic JSR-75 `FileConnection` operations use a virtual
  `file:///root/` volume backed by Panama's storage, separate from the SD
  card's actual root.
- **Camera:** `capture://video` and `capture://image` support 320×240 PNG
  snapshots from the outer camera. There is no live viewfinder or recording.
- **Analog input:** applications written for Panama can read raw Circle Pad
  and C-stick axes through `nanojava.Analog`. Existing games get arrow keys.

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
