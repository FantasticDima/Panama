# Panama

J2ME Loader for Homebrew Nintendo 3DS

Run J2ME (MIDP 2.0 / CLDC 1.1) games and applications — the `.jar` files
phones used to run — on a Nintendo 3DS, 2DS or 3DS XL through the homebrew
launcher.

The loader is a small front end around [Nano Java](vendor/nano-java), a
from-scratch J2ME runtime: a portable Java virtual machine in C, a CLDC/MIDP
class library written in Java, and a platform layer. It needs no phoneME,
KVM or Sun class libraries.

## Install

1. Copy `output/j2me-3ds.3dsx` to `sdmc:/3ds/` on the SD card.
2. Copy MIDlet suites (`.jar`) to `sdmc:/3ds/j2me/apps/`.
3. Start **J2ME Loader** from the homebrew launcher.

Only `.jar` files are needed. A `.jad` that came with a game can be ignored;
the loader reads the MIDlet class name from the jar's
`META-INF/MANIFEST.MF`.

Save data (record stores) is written to `sdmc:/3ds/j2me/rms/`.

## Using it

The launcher lists every jar in `sdmc:/3ds/j2me/apps` on the bottom screen
and the selected suite's manifest information on the top screen.

| Button | Launcher | In a game |
| --- | --- | --- |
| A | run the selected game | fire / select |
| B | exit to the homebrew launcher | right soft key |
| X | game settings | key `5` |
| Y | — | key `0` |
| START | rescan the folder | left soft key |
| SELECT | — | pause menu |
| L / R | page 10 apps | `*` / `#` |
| D-pad, circle pad | move the cursor | arrow keys |
| Touch screen | — | phone keypad, soft keys |

The bottom screen during a game shows a phone keypad (`1`–`9`, `*`, `0`, `#`)
that can be used with the stylus, the two soft-key labels (tapping the bar
above the keypad presses them) and, when enabled, an FPS counter.

**Pause menu** (`SELECT`): resume, toggle the screen rotation, toggle the FPS
counter, or quit to the launcher. Settings changed here are saved for that
game.

## Per-game settings

Most games pick up the screen size from the runtime and work as they are.
Games that hard-code a phone resolution can be given the right one. Press
**X** on a game in the launcher, or edit the file created next to it
(`Game.jar.ini`):

```ini
# J2ME 3DS settings for this game
width=240
height=320
rotate=auto
fps=0
volume=80
```

- `width` / `height`: the phone screen the MIDlet draws to. Common values are
  `176x208`, `176x220`, `240x320` and `320x240`. The launcher's settings
  screen cycles through a preset list.
- `rotate`: `auto` turns portrait canvases 90 degrees so they fill the top
  screen (default), `on` always turns, `off` never does. Toggle it in the
  pause menu as well. The D-pad follows the picture, so a rotated game
  still moves the way the screen looks.
- `fps`: show the frame-rate counter (`1` / `0`).
- `volume`: 0–100, applied to the 3DS master volume.

The built-in display sizes come from the manifest when the suite declares
Nokia display-size hints.

## Building

Requirements:

- [devkitPro](https://devkitpro.org/) with devkitARM and libctru (tested with
  devkitARM 16.1.0)
- A JDK 8 to compile the class library to Java 1.4 class files
  (`C:\Program Files\Eclipse Adoptium\jdk-8.0.504.1-hotspot` by default; edit
  `scripts/build-3ds.sh` to change the path)
- MSYS2, which comes with devkitPro

From the project root:

```sh
./scripts/build-3ds.sh
```

The script compiles the Java class library, embeds it into the executable and
builds the 3DS binary. The result is copied to:

- `output/j2me-3ds.3dsx` — the homebrew itself
- `output/j2me-3ds.smdh` — its icon/title metadata

No `.cia` is produced; the `.3dsx` runs through the Homebrew Launcher, Luma3DS
or any `.3dsx`-capable loader.

### Tests

The portable runtime has a host build with its own test suite:

```sh
./scripts/nj-host-test.sh
```

It builds the VM and class library for the desktop and runs the CLDC/MIDP
tests plus three sample MIDlets (audio, game, UI). The ZIP/DEFLATE/manifest
reader has an independent check in `test/verify.py`.

## How it is put together

```
vendor/nano-java/            J2ME runtime (CC0), unmodified except for the
  src/vm/                    new platform directory
  src/midp/
  src/audio/
  src/pal/pal.h              the platform contract
  platform/nds/              Nintendo DS front end (reference)
  platform/3ds/              this loader
    source/pal_3ds.c         screen, input, time, storage, keypad, menu
    source/audio_3ds.c       software mixer -> NDSP
    source/main.c            launcher, jar scanning, settings editor
    source/vm_start.c        VM lifetime
ctr/                         first milestone: standalone jar inspector
scripts/build-3ds.sh         full 3DS build
output/                      built binaries
```

Display: the top screen is a 400×240 RGB565 framebuffer stored transposed
(pixel `(x, y)` at index `x*240 + 239 - y`). J2ME's 15-bit frames are converted
through a 32K-entry RGB565 lookup table, nearest-neighbour scaled to fit, and
turned for portrait canvases. The bottom screen is a libctru console that
draws the keypad, soft keys and FPS counter.

Audio: the runtime's MIDI/PCM synthesizer drives 16 software voices; the mix
is streamed to NDSP channel 0 from the game loop (4 × 512-frame buffers). If
NDSP cannot start, games run silently.

Input: physical buttons are translated to MIDP key codes (`-1`…`-4` arrows,
`-5` fire, `-6`/`-7` soft keys), the circle pad and C-stick act as the D-pad,
and the touch keyboard sends the digit/`*`/`#` key codes.

## Status

Working: jar scanning and manifest parsing, MIDlet launching, canvas
rendering with scaling/rotation, physical and touch input, pause menu,
per-game settings, record stores, MIDI/PCM audio. The runtime and class
library pass their host test suite, and the 3DS front end builds cleanly
with devkitARM.

Not implemented (yet):

- `.jad` files (the loader only needs the jar, but a suite shipped as
  `game.jad` + `game.jar` still works when only the jar is copied)
- touch/pointer input for games — the bottom screen is the keypad
- MIDlet icons in the launcher, and jar-internal font/image scaling beyond
  what the runtime provides
- JSR-75 file access, Bluetooth, camera, SMS and other optional APIs
- `.cia` packaging, 3D, and the 3DS's extra buttons as game inputs

It is a homebrew project, so expect some games to need a different screen
size or to hit an unimplemented API. Please report those with the log shown
by the loader.

## Credits

- [Nano Java](https://github.com/mostazaniikkkk/Nano-Java) by mostazaniikkkk —
  the J2ME VM, class library and synthesizer (CC0 1.0).
- [libctru](https://github.com/devkitPro/libctru) and devkitARM for the 3DS
  toolchain and libraries.
- The earlier phoneME experiment lives in `phoneme-src/` and is not part of
  the build.

J2ME is a trademark of Oracle. Games are not included; use your own jars.
