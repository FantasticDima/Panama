<img width="2172" height="724" alt="Panama-logo" src="https://github.com/user-attachments/assets/1ef692dc-f9c1-4ba3-a6f7-7c7c4f891631" />

# Panama

Panama runs J2ME games and apps on a homebrew Nintendo 3DS. It uses the Nano
Java runtime in `vendor/nano-java` and accepts MIDlet `.jar` files.

## Install

Copy `output/Panama.3dsx` to the SD card's `3ds` folder and launch it from the
Homebrew Launcher. Alternatively, use `output/Panama.cia`, install that with
your usual CIA installer instead.

Put game jars in `sdmc:/3ds/j2me/apps/`. Panama reads the MIDlet details from
each jar's manifest; a separate `.jad` file is not needed. Record-store data
is saved under `sdmc:/3ds/j2me/rms/`.

## Using Panama

The launcher lists the jars it finds. Use the D-pad to select one; **A** runs
it, **X** opens its settings, **START** scans the folder again, and **B**
exits. **L** and **R** move through the list ten entries at a time. If a jar
declares more than one MIDlet, Panama lets you choose which one to start.

In a game, the touch screen provides a phone keypad and soft keys. The
physical controls map to game keys: D-pad for directions, **A** for fire,
**B** and **START** for the soft keys, **X** for `5`, **Y** for `0`, and
**L**/**R** for `*`/`#`. Press **SELECT** for the pause menu; there you can
resume, toggle screen rotation or the FPS counter, or return to the launcher.

The launcher's settings let you choose a game's screen size, rotation mode,
and FPS display. They are stored in a `Game.jar.ini` file alongside its jar.
The same file can also set volume:

```ini
width=240
height=320
rotate=auto
fps=0
volume=80
```

`rotate=auto` turns portrait games by default; `on` and `off` force the
choice. `volume` ranges from 0 to 100. The settings screen can restore the
default values with **Y**.

## Build

Build from the project root in the devkitPro MSYS2 shell. You need devkitPro
with devkitARM and libctru, plus JDK 8 for compiling the Java class library.
The build script currently expects JDK 8 at
`C:\Program Files\Eclipse Adoptium\jdk-8.0.504.1-hotspot`; edit the `PATH`
line in `scripts/build-3ds.sh` if yours is elsewhere.

```sh
./scripts/build-3ds.sh
```

The script builds `output/Panama.3dsx` and `output/Panama.smdh`. It also
builds `output/Panama.cia` when `makerom` and `bannertool` are available on
`PATH` or in a supported `tools` subfolder; without them, the `.3dsx` build
still completes. The CIA icon and banner sources are in
`vendor/nano-java/platform/3ds/cia/`. To regenerate the PNG and silent banner
audio after changing the artwork, run `python3 scripts/make-art.py`.

The Nano Java host test suite can be run with:

```sh
./scripts/nj-host-test.sh
```

## Project layout

- `vendor/nano-java/` contains the portable VM, class library, and audio
  runtime.
- `vendor/nano-java/platform/3ds/` contains the 3DS launcher, UI, input,
  display, storage, and audio layers.
- `scripts/build-3ds.sh` builds the 3DS app; `scripts/make-art.py` creates its
  icon and banner artwork.
- `output/` contains the ready-to-use 3DS packages (Which you can also find in the releases).

Panama is an homebrew app and does not include games. Some MIDlets may need a
different screen size or use APIs the runtime does not provide, even tho that's very rare, i am working on fixing it.

AI has helped this months long project, Github Copilot was finally (and only) used for faster commits for the repo, purely for simplicity of use. 
