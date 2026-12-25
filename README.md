<p align="center">  
  <img width="50%" alt="Cobra Splendente" src="logo/Cobra_Splendente_logo.jpg" />
</p>

Konami's Cobra arcade hardware on a PC, by static recompilation: its two games, **Racing Jam DX** and **Fighting Wu-Shu 2nd!**.

The board has three PowerPC CPUs (603 main, 604 graphics, 403 sub) and a disk. A Windows launcher takes your own ROM zip and CHD,
translates the game's three programs to C, compiles them and leaves an executable. Nothing of the game is, or ever will be, in this repository.

## State

Both games run, from the boot tests to races and fights, with sound, on Windows (and Linux, for development).

- `src/` the board: the three CPUs, FIFOs, disk, graphics chip, sound, tilemaps, the JVS panel; `src/games.c` is all that differs between the
  games. `src/recomp/` the recompiler. `src/host/` the game's window,
  renderer and controls. `src/launcher/` the launcher. `engine/` menu, display, bindings, audio and force feedback code.
- Only part of the instructions is still interpreted (less than 1%): code reached in ways the recompiler does not see.
- Not done: the TMS57002 effects chip, link play, Linux and macOS launchers.

## The Windows release

`dist/build-windows.sh` (Linux, with zig 0.16.0) makes `out/cobrasplendente-windows.zip`: the launcher, the program without the game, headers, fonts and
an empty `roms` folder. On Windows: put `racjamdx.zip` and `676a04.chd`, or `bujutsu.zip` and `645c04.chd`, in `roms`, start `CobraSplendente.exe`, choose the game and press "Build the game".

## Development on Linux

    ./build.sh                          build/headless: the board alone, interpreted, no window
    ./build.sh ROMS.zip DISK.chd        also build/headless_ID and build/game_ID (in a window), recompiled; ID: racjamdx, bujutsu

`build/headless ROMS DISK FRAMES [picture every N frames] [prefix]`; `COBRA_KEYS`, `COBRA_WAV`, `COBRA_NVRAM`, `COBRA_REC` are described in
`src/headless.c` and `src/ppc.c`.

## Licence

MIT. Parts derive from MAME (BSD-3-Clause): see `THIRD_PARTY.md`.

## Widescreen

Every frame the game writes a list of OpenGL-like commands (perspective, viewport, orthographic view, objects) and the function at `80e0` carries it out.
`src/wide.c` gives that function a copy with a wider aspect for the views that fill the screen, and the windows and 2D figures narrowed to match; the renderer
draws the result at its real width. The tilemaps (K001604) stand in the middle; in a race their left and right parts go to the screen's edges.

The game asks the graphics chip for half the screen's width (register 0x90) when it starts. It must read 256.0: with 0 it never sets a viewport, and the
windows' sizes have to be guessed, the scene is 400 lines high instead of 384 and the mirror does not mirror.

## Racing Jam DX (`src/scene.c`)

The course is a grid of cells with pieces in them, and groups of pieces that also have one coarse model each. For every picture the main CPU asks a function
(`265c4`) whether a cell, a group or a piece is in sight and how far away it is; from 5000 units on, a group is drawn as its coarse model. The function's limits
are for a 4:3 picture: 32768 units, 16384 for small things and on the winding roads, there also 1700 units up or down.

- Machine > Wide sides (on): further, and wider by as much as the picture is. The height limit stays: the other loops of the road have no hill under them.
- Machine > Course in the distance (arcade): "detailed" answers "near" for groups up to 48000 units, so their pieces are drawn.
- Both off, and always for the mirror: the game's own function. A picture's drawing commands have 64 KB; at most 28 KB were used with both on (the four race
  courses, one of the gymkhanas and 11,000 frames of the demo), and no picture was lost. Tests: `COBRA_FAR=0/1`, `COBRA_FINE=0/1`.

<p align="center">  
  <img width="100%" alt="Racing Jam Title" src="logo/racingjam_title.png" />
  <img width="100%" alt="Racing Jam In-game 1" src="logo/racingjam_ingame_1.png" />
  <img width="100%" alt="Racing Jam In-game 2" src="logo/racingjam_ingame_2.png" />
</p>

## Timing

- The graphics program shows a picture as soon as it is drawn if the vertical blank has not ended, else at the next one. The blank is therefore short here
  (5 % of a frame, as on a monitor), so that every picture appears at the start of a frame.
- One emulated cycle runs one instruction. The 603 and the 604 did better than that, so they get 2 and 3 times the cycles (the time base is unchanged);
  with less, busy scenes lose pictures. `COBRA_SPEED=main,gfx` tries other values.
- The game programs the display chip (K001604) with 644 x 450 points a frame, as its NWK-TR version does (MAME: 64 MHz / 4 / 644 / 450). With the same
  16 MHz point clock that is 55.21 Hz; the Cobra's own crystal has not been seen, but the race clock agrees: it counts 1/56 s per frame, whatever the rate.
  The default is 60 Hz, 8.7 % faster than that, because most displays can only show 60 evenly. Machine > Speed gives the original one, for G-Sync and
  FreeSync displays: a timer starts every frame and the display follows.
- `racingjam.log` gets a `[PACE]` line every 1800 frames: time between frames, late ones, computing time, frames without a new picture.

## Fighting Wu-Shu 2nd!

- No LAN board: no tilemaps, and the controls are a JVS panel on the sub CPU's serial port (`src/jvs.c`, `src/p403.c`). The game's SHOT1, SHOT2, SHOT3 (guard,
  punch, kick) are the panel's buttons 4, 1 and 2.
- The graphics chip shows one picture per vertical blank; the status register says so. Without it light scenes ran up to seven times too fast.
- The main CPU puts its drawing commands in a ring of 256 buffers and waits only when it is full, so that up to 27 pictures were waiting and every button
  answered that much later. `src/queue.c` holds the main CPU while more than one waits.
- Widescreen: a wider aspect for the game's `gluPerspective` (`eda4`); flat shapes, all their points at depth 1, are narrowed in `src/gfx.c`.
- Wide sides (`src/scene.c`): a stage is up to 256 parts. For every picture the function at `c4bd8` makes the four planes at the picture's edges, the two at
  the sides for an aspect of 1.28 (the word at `da744`); a part, or a fighter, outside them is not drawn. The word follows the picture's width. Checked on
  the 12 stages: nothing changes in the 4:3 middle, and at the sides nothing is missing any more against a run with far wider planes; no picture is lost up
  to 32:9. After that test come rules written for each stage (`44ca4`): walls the camera stands behind are hidden or faded; they stay.
  `COBRA_STAGE=0..11` makes `build/headless_bujutsu` fight on that stage.
- Depth and stencil (`src/gfx.c`): registers b8 and bc are half the size and the middle of the depth range (`glDepthRange`). The lake and the rocks far away are
  drawn in the last tenth of it and the mist over all of it, so the mist lies on the lake although its plane is below; with depth by distance alone it was hidden.
  Pictures take turns with the two halves of the depth buffer, which is never cleared. The stencil (8001c: test, reference, mask; 80054: what becomes of it)
  keeps shadows on the floor, off the fighters, and never twice as dark. Racing Jam DX uses neither.
- Its clock counts 1/60 s per frame, so there is no "original speed" here. The monitor's own rate is not known: the program sets no video timing.
- Main RAM: `178455` / `178471` credits of player 1 / 2, `17861e` service mode.

<p align="center">  
  <img width="100%" alt="Fighting Wu-Shu 2nd! Title" src="logo/fightingwushu2nd_title.png" />
  <img width="100%" alt="Fighting Wu-Shu 2nd! Attract Mode" src="logo/fightingwushu2nd_attractmode.png" />
  <img width="100%" alt="Fighting Wu-Shu 2nd! In-game" src="logo/fightingwushu2nd_ingame.png" />
</p>

## Filters and Antialiasing (`src/host/`)

- The board filters its textures bilinearly and has smaller copies of none (its OpenGL knows mipmaps; the games never ask for them). That is the default, done
  by the shader straight from the board's texture memory.
- Trilinear and anisotropic (`texcache.c`): ordinary textures with mipmaps, kept by address, size and format, made again when their memory changes.
- MSAA: the picture's buffers have several samples; shapes cut out of a texture (signs, fences, hair) get soft edges through alpha to coverage. FXAA and SMAA (`aa.c`)
  run once a picture, between the scene and the first flat shape after it, so the writing stays sharp. Tests: `ENG_AA=0..5`, `ENG_TEX_FILTER`, `ENG_TEX_ANISO`.
- The shapes of the last picture are kept, so a changed filter shows at once while the game stands still (P, then F7 / F8). In Racing Jam DX most of the jagged look
  is inside the textures (the road's lines): antialiasing changes about 1 % of the points, the texture filter four times as many.

<p align="center">  
  <img width="100%" alt="Racing Jam DX antialiasing modes" src="logo/racingjamdx_antialiasing.png" />
</p>

