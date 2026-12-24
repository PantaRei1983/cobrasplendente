# cobrasplendente

Konami's Cobra arcade hardware on a PC, by static recompilation: **Racing Jam DX** first, Fighting Wu-Shu 2nd! later.

The board has three PowerPC CPUs (603 main, 604 graphics, 403 sub) and a disk. A Windows launcher takes your own ROM zip and CHD,
translates the game's three programs to C, compiles them and leaves an executable. Nothing of the game is, or ever will be, in this repository.

## State

Racing Jam DX runs: boot tests, demo, menus, races, sound, on Windows (and Linux, for development).

- `src/` the board: the three CPUs, FIFOs, disk, graphics chip, sound, tilemaps. `src/recomp/` the recompiler. `src/host/` the game's window,
  renderer and controls. `src/launcher/` the launcher. `engine/` menu, display, bindings, audio and force feedback code.
- Only part of the instructions is still interpreted (less than 1%): code reached in ways the recompiler does not see.
- Not done: the TMS57002 effects chip, link play, widescreen, Linux and macOS launchers, Fighting Wu-Shu 2nd!.

## The Windows release

`dist/build-windows.sh` (Linux, with zig 0.16.0) makes `out/cobrasplendente-windows.zip`: the launcher, the program without the game, headers, fonts and
an empty `roms` folder. On Windows: put `racjamdx.zip` and `676a04.chd` in `roms`, start `cobrasplendente.exe`, press "Build the game".

## Development on Linux

    ./build.sh                          build/headless: the board alone, interpreted, no window
    ./build.sh ROMS.zip DISK.chd        also build/headless_rec and build/racingjam (the game in a window), recompiled

`build/headless ROMS DISK FRAMES [picture every N frames] [prefix]`; `COBRA_KEYS`, `COBRA_WAV`, `COBRA_NVRAM`, `COBRA_REC` are described in
`src/headless.c` and `src/ppc.c`.

## Licence

MIT. Parts derive from MAME (BSD-3-Clause): see `THIRD_PARTY.md`.

## Timing

- The graphics program shows a picture as soon as it is drawn if the vertical blank has not ended, else at the next one. The blank is therefore short here
  (5 % of a frame, as on a monitor), so that every picture appears at the start of a frame.
- One emulated cycle runs one instruction. The 603 and the 604 did better than that, so they get 2 and 3 times the cycles (the time base is unchanged);
  with less, busy scenes lose pictures. `COBRA_SPEED=main,gfx` tries other values.
- The machine runs at 60 Hz. The game's own race clock counts exactly 1/56 s per frame, whatever the refresh rate, so the cabinet's monitor probably ran
  at about 56 Hz: at 60 the game is some 7 % faster than it was there. The monitor's real rate has not been measured.
- `racingjam.log` gets a `[PACE]` line every 1800 frames: time between frames, late ones, computing time, frames without a new picture.
