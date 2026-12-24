# cobrasplendente

Konami's Cobra arcade hardware on a PC, by static recompilation: **Racing Jam DX** first, Fighting Wu-Shu 2nd! later.

The board has three PowerPC CPUs (603 main, 604 graphics, 403 sub) and a disk. The aim is a Windows launcher that takes your own ROM zip and CHD,
translates the game's three programs to C, compiles them and leaves an executable. Nothing of the game is, or ever will be, in this repository.

## State

Work in progress: there is no launcher and no window yet.

- The three CPUs (interpreter), the FIFOs, shared memory, 403 peripherals, disk, graphics chip (software) and tilemaps work: Racing Jam DX passes
  its boot tests, loads from the disk and runs its attract mode and test menu.
- The recompiler translates the three programs to C (`./build.sh ROM_DIR DISK_IMAGE` builds `build/headless_rec`), and the sound chip plays.
- `build/racingjam` is the game in a window (SDL2, OpenGL 3): run it with the ROM zip and the CHD in a `roms` folder beside it.
- Missing: the Windows build and its launcher.

`./build.sh` builds `build/headless`, a test program for Linux without a window:

    build/headless ROM_DIR DISK_IMAGE FRAMES [picture every N frames] [prefix]

`ROM_DIR` holds `676a01.33d`, `676a02.24r` and `676a03.u17`; `DISK_IMAGE` is the raw disk (the CHD unpacked).

## Licence

MIT. Parts derive from MAME (BSD-3-Clause): see `THIRD_PARTY.md`.
