# Panama — Nintendo 3DS platform layer

This directory adds a Nintendo 3DS (devkitARM / libctru) front end to the
portable Nano Java runtime in `../../src`.

## Files

| File | Purpose |
| --- | --- |
| `source/main.c` | Launcher: scans `sdmc:/3ds/j2me/apps`, matches JADs to jars, displays PNG icons and runs the selected MIDlet. |
| `source/ui.c`, `source/ui.h` | Character-cell UI shared by the launcher and the in-game controls. |
| `source/pal_3ds.c` | `src/pal/pal.h` implementation: time, storage, input, RGB565 blit, touch keypad, and pause menu. |
| `source/audio_3ds.c` | `pal_audio_*`: the runtime's 16-voice synthesizer mixed in software and streamed to NDSP. |
| `source/vm_start.c` | VM/class library lifetime. Kept separate because `<3ds.h>` defines a `Thread` type that clashes with the VM's. |
| `source/settings.c` | Per-game `.ini` files; see [settings](../../../../README.md#per-game-settings). |
| `source/camera.c`, `source/snapshot.c` | Capture one QVGA frame and encode it as a PNG. |
| `source/network_3ds.c` | Start and stop libctru sockets for the room transport in `../../src/midp/lan.c`. |
| `source/ctr_platform.h` | Shared declarations of the front end. |
| `Makefile` | devkitARM build; embeds `build/3ds-data/classlib.bin`. |

## Build

Use `scripts/build-3ds.sh` from the project root, which first produces the
class library and then calls `make` here. Building this directory alone
requires `../../build/3ds-data/classlib.bin` to exist.

## Display notes

libctru's `consoleInit` switches the screen it is given to RGB565 and turns
double buffering off; the top and bottom screens are therefore both
`u16` framebuffers after `ctr_platform_init()`.

The 3DS stores a 400×240 framebuffer transposed: the pixel at `(x, y)` is
`fb[x * 240 + (239 - y)]`. This is the same addressing libctru's console
uses. `pal_present` clears the buffer, maps the 15-bit J2ME frame (bits 0–4
red, 5–9 green, 10–14 blue) to RGB565 through a lookup table, and writes it
scaled and optionally rotated 90° clockwise.

Changing the framebuffer format or enabling double buffering would require
revisiting `clear_top()` and the two write loops in `pal_present()`.

## Input notes

MIDP key codes: arrows `-1`…`-4`, fire `-5`, left/right soft keys `-6`/`-7`.
`SELECT` opens the pause menu. Press `L` there to switch between keypad
and pointer input. Pointer mode maps the bottom-screen mirror through the
same scaling and rotation tables as the top screen, then sends MIDP press,
drag and release events.

## Audio notes

`SYNTH_SLOTS` players drive 16 shared voices. `audio_3ds.c` implements the
`SynthHw` interface with software oscillators (copying each 32-sample wave,
so later note changes do not alter a playing channel) and mixes 512 stereo
frames at a time into four `linearAlloc`'d NDSP wave buffers. The pump runs
from `pal_present`, `pal_wait` and the pause-menu loop; nothing is mixed on
the NDSP thread, so synthesizer state needs no locking.
