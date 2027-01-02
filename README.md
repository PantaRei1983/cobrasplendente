<p align="center">
  <a href="https://recomplauncher.com/game/cobrasplendente"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>
</p>

<p align="center">  
  <img width="50%" alt="Cobra Splendente" src="logo/Cobra_Splendente_logo.jpg" />
</p>

Five of Konami's arcade boards on a PC, by static recompilation:

- the **Cobra**, with its two games, **Racing Jam DX** and **Fighting Wu-Shu 2nd!**: three PowerPC CPUs (603 main, 604 graphics, 403 sub) and a disk;
- the **NWK-TR**, with **Racing Jam**, **Racing Jam: Chapter II** and **Thrill Drive**: a PowerPC 403, a 68000 for the sound, and two video boards that draw the
  pictures in turn, each with a SHARC and a 3dfx Voodoo.

A launcher, for Windows and Linux, takes your own files, translates the game's programs to C, compiles them and leaves an executable. Nothing of the game is, or ever will be, in this repository.

FUN FACT: 'Cobra Splendente' (IPA: [ˈkɔːbra splenˈdɛnte]) in italian means "Shining Cobra" :)

Actual version is v0.50b (public beta, for Windows and Linux)

> **The Linux version is new, and I have not tried it on a Linux PC of my own.** It was built and tried on a virtual screen only: no real graphics card, sound
> card, gamepad, wheel or Steam Deck. If something does not work, please open an [issue](https://github.com/PantaRei1983/cobrasplendente/issues), with your
> distribution, your graphics card and the game's log, the `.log` file beside it.

<p align="center">  
  <img width="100%" alt="Cobra Splendente launcher v0.50b" src="logo/launcher.jpg" />
</p>

## New in v0.50b

- **Three more games, from the NWK-TR board**: Racing Jam, Racing Jam: Chapter II and Thrill Drive (all Konami, 1998). Their PowerPC program and their SHARC program are
  both recompiled. They have what the other games have: any resolution, real widescreen up to 32:9 with the panels at the edges, trilinear and anisotropic
  filters, FXAA, SMAA and MSAA, wheel, force feedback, gamepad vibration, free play, quick start, 60 or 55.2 Hz, and "Wide sides": the scenery to the horizon.
- **Thrill Drive at 60 pictures a second**: the arcade draws 30. Between two of them another is drawn, with everything half way; the game's own speed does not
  change. Esc, Machine, Speed: "60 Hz, 60 fps", "60 Hz, 30 fps as the arcade", or "original, 55.2 Hz". At 60 Hz it does not slow down in busy places any more.
- **Thrill Drive to the horizon**: the arcade shows a block or two, and buildings and hills appear all at once, mountains piece by piece. Esc, Machine, "Draw distance":
  "far", "farthest" or the arcade's own. What is new on the horizon fades in, and the distance costs little: the game stays at 60 pictures a second.
- **Racing Jam and Chapter II: every version in one**. Esc, Machine, "Cabinet" chooses the machine they were sold in (with a hand brake, a clutch and a gate of gears, or
  without), "Region" its country. MAME has a set for each; the program is the same, so the main set is enough.
- **A launcher for Linux** (x86-64), the same as on Windows: it takes your files, gets the C compiler, builds the games, starts them and updates itself. An
  AppImage (one file) or a `.tar.gz`, for every distribution of 2019 or later. It has not been tried on a real PC yet: see the note above.
- **RecompLauncher**: Easy Setup builds all five games, on Windows and on Linux, and each has its settings there. New among them: the resolution, desktop or exclusive full
  screen, the window's size, the aspect ratio, free play and quick start.
- **Recordings**: every session is recorded, all games (`GAME_last.rec` beside the game, the one before as `GAME_prev.rec`; small text files with what the player did). The
  same session comes out of it again, to the last bit: drop the file on the game's window or its program, hold Tab to go faster. F9 keeps a copy in `recordings/`. Something
  went wrong? Send the recording with the report.
- **Desktop full screen** does not make the monitor go black for a moment any more, at the start or when another window comes in front (NVIDIA).
- **"Starting the machine..."** counts to 100 % and gets there when the game is ready.
- **The sound keeps its pitch** when frames take a little longer than theirs. It used to slow down like a tape, and everything in it sank.
- **"Low input lag" gives way in busy moments**, a start with all the cars together: the card may then finish one picture while the next is computed, and no frame is long.
  As soon as there is less to do the controls answer at once again.

## New in v0.40b

- **Easy Setup in RecompLauncher**: choose the folder with your MAME files once, folders inside are searched too, and the games are built by themselves. Play then
  starts the game at once.
- **5.1 surround**, in both games: Esc, Audio, "Speakers". The rear speakers also play what is in front, softer and a moment later, and the subwoofer the bass. The arcade is
  stereo, and so is the setting from the start. It is among the settings in RecompLauncher too.
- **Fighting Wu-Shu 2nd!, the rain** looks as on the arcade: its drops have their own light and transparency and pass behind things. They were plain white lines, in front of
  everything.
- **Fighting Wu-Shu 2nd! in widescreen**: rain, snow and petals fall over the whole width of the picture, no longer in its middle only.

## New in v0.30b

- **Ultrawide**: Display, "Aspect ratio" has 21:9 and 32:9, and an ultrawide resolution (3440x1440, 3840x1080, the custom ones of the graphics card's
  driver too) fills the screen, in exclusive and desktop full screen. A new resolution is only noted while it is being chosen: leaving the page asks whether
  to use it.
- **Exclusive full screen** is there at the first try and stays, from any resolution to any other. The game starts in front of the other windows.
- **Desktop full screen** comes and goes without a black screen; the resolution chosen is the game's own then, and the desktop keeps its.
- **Racing Jam DX, gamepad vibration** with what the arcade's steering motor does: a light hum in the bends, a jolt against a wall or another car. Esc, Controls,
  "Gamepad vibration": OFF to 200%.
- **Racing Jam DX, the race in widescreen**: the course map, the cars' marks and the rev counter's needle are in shape and in their place.
- **Racing Jam DX**: now and then (about one race in a hundred) the game stopped for good at the finish. It does not any more.
- **The launcher** says by itself when a game is to be built again with the "Update the game" button, and shows its version in the title.

## New in v0.21b

- **The launcher updates itself**: "Check for updates", under its version. See [Install and play](#install-and-play).
- **Racing Jam DX, gymkhana courses in widescreen**: the speedometer is in one piece again. So are the writings that came apart there and in other races
  (`HEAT 1`, `ARE YOU LOST?`, `COURSE MISS`, `TIME IS UP!`).
- **Racing Jam DX, the mirror**: in the tunnel of the night course it showed only the sky. It shows everything behind the car now, on all the courses.
- **Sound**: the music has no more tiny holes, heard as ticks, and there are no more crackles at a race's start at 60 Hz.
- **Speed**: busy pictures, such as a start with all the cars in sight, take a third less time to work out, so the frames follow each other more evenly.

## What you need

A 64-bit Windows 10 or 11, or a 64-bit (x86-64) Linux of 2019 or later; a graphics card with OpenGL 3, about 1 GB free while a game is built, and **your own dump** of
the game: the files MAME uses.
They are not here and there are no links to them: please do not ask for them.

| Game | MAME set | ROMs | Hard disk |
|---|---|---|---|
| **Racing Jam DX** | `racjamdx` | `racjamdx.zip` | `676a04.chd` |
| **Fighting Wu-Shu 2nd! (ver JAA)** | `bujutsu` | `bujutsu.zip` | `645c04.chd` |
| **Racing Jam** | `racingj` | `racingj.zip` | none |
| **Racing Jam: Chapter II** | `racingj2` | `racingj2.zip` | none |
| **Thrill Drive (UDE)** | `thrilld` | `thrilld.zip` | none |

One game alone is fine too. Mind the names: the zip is called after the MAME set, the CHD after the label on the disk.

### Inside the zips

The Cobra's games, three files each, all of 524,288 bytes (512 KB):

**`racjamdx.zip`**

| File | CRC-32 | SHA-1 |
|---|---|---|
| `676a01.33d` | `1e6238f1` | `d55949d98e9e290ceb8c018ed60ca090ec16c9dd` |
| `676a02.24r` | `371978ed` | `c83f0cf04204212db00588df91b32122f37900f8` |
| `676a03.u17` | `66f77cbd` | `f1c7e50dbbfcc27ac011cbbb8ad2fd376c2e9056` |

**`bujutsu.zip`**

| File | CRC-32 | SHA-1 |
|---|---|---|
| `645a01.33d` | `cb1a8683` | `77b7dece84dc17e9d63242347b7202e879b9a10e` |
| `645a02.24r` | `7d1c31bd` | `94907c4068a488a74b2fa9a486c832d380c5b184` |
| `645a03.u17` | `086abd0b` | `24df439eb9828ed3842f43f5f4014a3fc746e1e3` |

MAME also lists `m48t58-70pc1.17l` for both of them: nobody has dumped it and it is not needed. The checksum of the zip itself means nothing, it
changes with the program that made it: the files inside count.

The NWK-TR games (a file that MAME gives to two of them may be in the other's zip, if both are in the same folder):

<details><summary><b><code>racingj.zip</code></b></summary>

| File | Bytes | CRC-32 |
|---|---|---|
| `676a04.16t` | 2,097,152 | `d7808cb6` |
| `676a05.14t` | 2,097,152 | `fb4de1ad` |
| `676a09.16p` | 4,194,304 | `f85c8dc6` |
| `676a10.14p` | 4,194,304 | `7b5b7828` |
| `676a13.8x` | 4,194,304 | `29077763` |
| `676a14.16x` | 4,194,304 | `50a7e3c0` |
| `676gna08.7s` | 524,288 | `8973f6f2` |
| `676gnc01.27p` | 2,097,152 | `690346b5` |
| `gq676ua_m48t58y.35d` | 8,192 | `cd182438` |

</details>

<details><summary><b><code>racingj2.zip</code></b></summary>

| File | Bytes | CRC-32 |
|---|---|---|
| `676a04.16t` | 2,097,152 | `d7808cb6` |
| `676a05.14t` | 2,097,152 | `fb4de1ad` |
| `888a01.27p` | 2,097,152 | `d077890a` |
| `888a06.12t` | 2,097,152 | `00cbec4d` |
| `888a08.7s` | 524,288 | `55fbea65` |
| `888a09.16p` | 4,194,304 | `11e2fed2` |
| `888a10.14p` | 4,194,304 | `328ce610` |
| `888a13.8x` | 4,194,304 | `2292f530` |
| `888a14.16x` | 4,194,304 | `6a834a26` |
| `gq888ua_m48t58y.35d` | 8,192 | `1903f6c1` |

</details>

<details><summary><b><code>thrilld.zip</code></b></summary>

| File | Bytes | CRC-32 |
|---|---|---|
| `713a04.16t` | 2,097,152 | `c994aaa8` |
| `713a05.14t` | 2,097,152 | `6f1e6802` |
| `713a08.7s` | 524,288 | `6a72a825` |
| `713a09.16p` | 4,194,304 | `058f250a` |
| `713a10.14p` | 4,194,304 | `27f9833e` |
| `713a13.8x` | 4,194,304 | `b795c66b` |
| `713a14.16x` | 4,194,304 | `5275a629` |
| `713be01.27p` | 2,097,152 | `d84a7723` |
| `gc713ud.2g` | 548 | `fc9563f5` |
| `gm676ua_m48t58y.35d` | 8,192 | `2aeeda76` |

</details>

### The hard disks (CHD)

| File | SHA-1 (the one in MAME) | Data SHA-1 |
|---|---|---|
| `676a04.chd` | `8e89d3e5099e871b99fccba13adaa3cf8a6b71f0` | `c3d219568e0a56f1ce4876cf0281f1e91806a569` |
| `645c04.chd` | `c0aabe69f6eb4e4cf748d606ae50674297af6a04` | `b20f7ec6dce50727553549187df8bf16b30025bf` |

**These are written inside the CHD; they are not the SHA-1 of the file.** 7-Zip, `Get-FileHash` or a checksum site give another number, and that is no
fault: the same disk can be compressed in different ways, and then size and checksum of the file differ. To see the right ones, use the `chdman` that comes with MAME:

    chdman info -i 676a04.chd

and compare its lines `SHA1` and `Data SHA1` with the table.

### Or let the launcher check

It knows the files by what is in them, not by their names: the ROMs by their CRC-32, the disk by its SHA-1. Put them in `roms` or drop them on its window; a
CHD of another game, or a file that is not needed, is refused and the launcher says so. Leave the zips and the CHDs as they are, do not unpack them.

## Install and play

### Windows

1. Download the Windows zip from the [Releases](https://github.com/PantaRei1983/cobrasplendente/releases) page and unpack it in a folder of yours (not in Program Files).
2. Put the files above in its `roms` folder.
3. Start `CobraSplendente.exe`, choose the game and press **Build the game**. The first time it downloads a C compiler (99 MB); it takes a few minutes.
4. Press **Play**. The games (`RacingJamDX.exe`, `FightingWuShu2nd.exe`, `RacingJam.exe`, `RacingJam2.exe`, `ThrillDrive.exe`) can then be started by themselves too; they read the files where they are, so keep them.

### Linux

From the [Releases](https://github.com/PantaRei1983/cobrasplendente/releases) page take one of the two:

- **`CobraSplendente-v...-x86_64.AppImage`**: one file, nothing to unpack. Put it in a folder of your own, make it executable (its Properties, or `chmod +x`) and start it. It
  makes a folder `CobraSplendente` beside itself, where your files, the games and the settings are.
- **`CobraSplendente-linux-v....tar.gz`**: the same as a folder. Unpack it in your home folder.

Then:

1. Put the files above in the `roms` folder, or drop them on the launcher's window.
2. (`.tar.gz`) Start `CobraSplendente`.
3. Choose the game and press **Build the game**: a C compiler (98 MB) is downloaded into the launcher's own folder, nothing is installed in
   the system. If a double click on the `.tar.gz`'s launcher does nothing, open a terminal in the folder: `sh CobraSplendente.sh`.
4. Press **Play**. The games can then be started by themselves too.

The downloads need `curl` or `wget`, the "Choose..." buttons `kdialog` or `zenity`; a desktop usually has them (without the latter, drop the files on the window).
On a Steam Deck do this in the desktop mode, then add the games to Steam as non-Steam games.

### Both

**With [RecompLauncher](https://recomplauncher.com)** its Easy Setup does all this: choose the folder with your MAME files (those of one game are enough, folders
inside are searched too) and press **Set Up**. **Play** then starts the game at once.

**"Windows protected your PC"?** (Windows) `CobraSplendente.exe` has no digital signature, so Windows may show this blue window the first time you start it. Press
**More info**, then **Run anyway**. Do so only with a package downloaded from this repository's Releases page.

**To update**, press **Check for updates** in the launcher, at the bottom left. It asks GitHub for the newest release only when you press it. If there is a newer
one it downloads it, checks its SHA-256, puts it in the same folder and starts again. ROMs, disks, settings and games stay where they are, and if anything goes
wrong the folder stays as it was. Then press **Update the game** for each game. v0.20b does not have the button yet: unpack the new version over its folder by hand.

Keys, wheel, service mode and all the options are described in `READ ME.txt`, in the package. This is a beta: something wrong? Tell what happened and attach the game's log, the `.log` file beside it.

## State

The Cobra's games run, from the boot tests to races and fights, with sound, on Windows; on Linux too, but only on a virtual screen so far. The NWK-TR's are new:
they boot, play their demos and are driven, with sound; how well they match a real machine to the last detail has not been compared, for want of one.

- `src/` the board: the three CPUs, FIFOs, disk, graphics chip, sound, tilemaps, the JVS panel; `src/games.c` is all that differs between the
  games. `src/recomp/` the recompiler. `src/host/` the game's window,
  renderer and controls. `src/launcher/` the launcher. `engine/` menu, display, bindings, audio and force feedback code.
- `src/nwk/` the NWK-TR board: see [below](#the-nwk-tr-games).
- Only part of the instructions is still interpreted (less than 1%): code reached in ways the recompiler does not see.
- Not done: the reverb of the sound chip (RF5C400), link play, a macOS launcher.

## The Windows release

`dist/build-windows.sh` (Linux, with zig 0.16.0) makes `out/cobrasplendente-windows.zip`: the launcher, the program without the game, headers, fonts and
an empty `roms` folder.

`recomplauncher.json` goes into the zip too: it tells [RecompLauncher](https://recomplauncher.com) which program to start, where the saves are and which settings
to show (the screen, the resolution, the filters and so on, for each game; `docs/recomplauncher.schema.json` in RecompLauncher's repository checks it). Its Easy Setup runs `CobraSplendente.exe --prepare --files=FOLDER`, which builds without a window every game whose files are there, prints how far it is and
leaves `prepared.txt`; `--play=ID`, with MAME's name of the game, starts a built game directly, and opens the launcher's window for one that is not. When RecompLauncher starts the launcher, the button for updates is not there: RecompLauncher brings the new versions itself.

The launcher's update (`src/launcher/update.c`) takes the release with the highest version in its tag (`v0.21b`; one without letters is newer than its betas)
that is not a draft and has a zip with `windows` in its name. The version of the launcher itself is `VERSION` in `src/launcher/work.h`. Tests:
`COBRA_UPDATE_URL`, the address of another answer like GitHub's, with the zip beside it.

## The Linux release

`dist/build-linux.sh` makes `out/cobrasplendente-linux.tar.gz` and `out/CobraSplendente-x86_64.AppImage`; what it needs is at its top. The same launcher, with `src/launcher/linux.c` in place of `win.c`.

- One package for all distributions: launcher, games and SDL2 (inside them) are compiled by zig for glibc 2.28. SDL2 takes X11, Wayland, PulseAudio, ALSA and udev from
  the system when it runs, and the OpenGL functions are loaded then too (`-DENG_GL_DYN`, `engine/gl_dyn.c`), so no library is needed at the start but the C library.
- The game's log is written beside it, but goes to the terminal when it is started from one.
- The AppImage begins with the AppImage project's own static runtime, so no `libfuse2` is needed. `dist/AppRun` starts the launcher in `CobraSplendente/` beside the file, or in
  `~/.local/share` where that cannot be written to, and copies `engine/` there once for each version. Unpacked into a plain folder it works in that folder.
- The update takes the `.tar.gz` with `linux` in its name; the AppImage takes the new AppImage, which goes in its own place in one step. `CobraSplendente.sh` is for RecompLauncher and for a folder unpacked without the files' permissions.
- Tried (Ubuntu 24.04, X11 without a screen, OpenGL without a graphics card): all five games built with `--prepare` from the AppImage unpacked into a plain folder, as
  RecompLauncher does, and started with `--play` and settings written from outside; four
  pictures of a Racing Jam DX race are the development build's, bit for bit; Play, `--play` and the update, with curl and with wget. Not tried: Wayland, real graphics, sound, controllers.

## Development on Linux

    ./build.sh                          build/headless, build/headless_nwk: the boards alone, interpreted, no window
    ./build.sh ROMS.zip DISK.chd        also build/headless_ID and build/game_ID (in a window), recompiled; ID: racjamdx, bujutsu
    ./build.sh ROMS.zip                 the same for racingj, racingj2, thrilld

`build/headless ROMS DISK FRAMES [picture every N frames] [prefix]`; `COBRA_KEYS`, `COBRA_WAV`, `COBRA_NVRAM`, `COBRA_REC` are described in
`src/headless.c` and `src/ppc.c`. `build/headless_nwk ZIP FRAMES [picture every N frames] [prefix]`: `NWK_KEYS`, `NWK_NVRAM`, `NWK_PCM`, `NWK_TIME` in `src/nwk/headless.c`
and `src/nwk/board.c`.

## Licence

MIT. Parts derive from MAME (BSD-3-Clause): see `THIRD_PARTY.md`.

## Widescreen

Every frame the game writes a list of OpenGL-like commands (perspective, viewport, orthographic view, objects) and the function at `80e0` carries it out.
`src/wide.c` gives that function a copy with a wider aspect for the views that fill the screen, and the windows and 2D figures narrowed to match; the renderer
draws the result at its real width. The tilemaps (K001604) stand in the middle; in a race the panels at their left and right go to the screen's edges,
in three bands of the picture that are moved as a whole or, when a writing is wider than its place (`TIME IS UP!`, `HEAT 1`), not at all (`src/host/render_gl.c`).
The map, the cars' marks on it and the rev counter's needle are drawn by the graphics chip, in an orthographic view whose numbers are floats; they go to the same edge.

A new resolution is only noted while it is being chosen; leaving the Display page asks about it (`engine/eng_screenask.h`). Resolution, window mode and shape change, are
saved and go back together (`engine/eng_screenmode.h`): an ultrawide resolution offers exclusive full screen, if the monitor lists that mode, and desktop full screen.
Desktop full screen is a window one row taller than the monitor: NVIDIA's OpenGL driver takes one of exactly its size for exclusive, and the screen goes black for a
moment. Switches between full-screen modes go by way of a window and are checked against the monitor (`engine/eng_fullscreen.h`: what SDL 2 gets wrong there); it also keeps the game in front at the start, and the launcher waits for its window before closing.

The game asks the graphics chip for half the screen's width (register 0x90) when it starts. It must read 256.0: with 0 it never sets a viewport, and the
windows' sizes have to be guessed, the scene is 400 lines high instead of 384 and the mirror does not mirror.

## Racing Jam DX (`src/scene.c`)

The course is a grid of cells with pieces in them, and groups of pieces that also have one coarse model each. For every picture the main CPU asks a function
(`265c4`) whether a cell, a group or a piece is in sight and how far away it is; from 5000 units on, a group is drawn as its coarse model. The function's limits
are for a 4:3 picture: 32768 units, 16384 for small things and on the winding roads, there also 1700 units up or down.

- Machine > Wide sides (on): further, and wider by as much as the picture is. The height limit stays: the other loops of the road have no hill under them.
- The mirror has a view of its own, up to 4096 units. It begins with a black rectangle at the greatest depth, which clears the race's depths behind it
  (`src/gfx.c`); without that, a tunnel's ceiling just over the car hid everything in the mirror that was further away.
- Machine > Course in the distance (arcade): "detailed" answers "near" for groups up to 48000 units, so their pieces are drawn.
- Both off, and always for the mirror: the game's own function. A picture's drawing commands have 64 KB; at most 28 KB were used with both on (the four race
  courses, one of the gymkhanas and 11,000 frames of the demo), and no picture was lost. Tests: `COBRA_FAR=0/1`, `COBRA_FINE=0/1`.

<p align="center">  
  <img width="100%" alt="Racing Jam Title" src="logo/racingjam_title.png" />
  <img width="100%" alt="Racing Jam In-game 1" src="logo/racingjam_ingame_1.png" />
  <img width="100%" alt="Racing Jam In-game 2" src="logo/racingjam_ingame_2.png" />
</p>

## Speed

At a race's start most of the time goes to the 604, which works out all the cars' shapes. Its writes to the graphics chip's command window (115,000 a picture)
are plain memory writes (`src/board.c`), and the outer loop finds the next piece of recompiled code in one small table (`src/ppc.c`).

## Sound

- The music comes from the disk in blocks of 0.74 s, by DMA from the 403 to a converter (`src/p403.c`, `src/sound.c`), and is heard while a block goes by. A block
  not chained to the one before counts its time from that one's end, for the converter never stops; and the music starts 512 samples late as a margin.
- The Cobra's sound DSP, a TMS57002, mixes the music and the sound chip. Both games give it the same program, and it is a plain mixer: what it computes is done in
  `src/sound.c`, with the volumes the games set, the music's fades among them. The program itself is not run. Racing Jam DX has two pairs of speakers: both are heard.
- NWK-TR: the volume in the test mode's sound options goes to two digital potentiometers (`src/nwk/board.c`). The three games are not equally loud as they were
  made, Racing Jam least of all: each has a factor in `src/games.c`, to be about as loud as Racing Jam DX.
- A frame brings a 60th of a second of sound however long it took. On a variable-refresh display frames of 17 to 21 ms are not seen, but they would drain the
  sound card's reserve, so the sound goes as slowly as the frames do (`engine/audio_out.c`); the reserve is 90 ms.
- Esc, Audio, "Speakers": stereo, or 5.1 surround (`engine/eng_speakers.h`). The board has two outputs, so the rear speakers get what plays in front, half as loud,
  15 ms late and without what is above 6 kHz, and the subwoofer what is below 120 Hz. The centre is left alone.

## Timing

- The graphics program shows a picture as soon as it is drawn if the vertical blank has not ended, else at the next one. The blank is therefore short here
  (5 % of a frame, as on a monitor), so that every picture appears at the start of a frame.
- One emulated cycle runs one instruction. The 603 and the 604 did better than that, so they get 2 and 3 times the cycles (the time base is unchanged);
  with less, busy scenes lose pictures. `COBRA_SPEED=main,gfx` tries other values.
- The game programs the display chip (K001604) with 644 x 450 points a frame, as its NWK-TR version does (MAME: 64 MHz / 4 / 644 / 450). With the same
  16 MHz point clock that is 55.21 Hz; the Cobra's own crystal has not been seen, but the race clock agrees: it counts 1/56 s per frame, whatever the rate.
  The default is 60 Hz, 8.7 % faster than that, because most displays can only show 60 evenly. Machine > Speed gives the original one, for G-Sync and
  FreeSync displays: a timer starts every frame and the display follows.
- The CPUs take turns of 18 us, but a message from the main CPU to the sub CPU arrives when it was sent, not at the start of the sub CPU's turn (`src/board.c`). Without that
  an answer could come before the question was over: the game sends, then notes that it waits, and about one race in a hundred stopped for good at the finish.
  If no new picture comes for ten seconds, the log says where the CPUs are.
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

## The NWK-TR games

All of `src/nwk/` runs on one thread, in turns of 100 us: the 403 (`src/ppc.c`, the Cobra's), the two SHARCs, the 68000.

- `board.c`: memory, the video boards' glue, the converter behind the wheel, the clock, time. The two boards draw the pictures in turn; a register of the 403 says which one is seen.
  Thrill Drive uses one only.
- `sharc.c`, `sharc_ops.h`: the ADSP-21062. Every operation is one function, used by the interpreter and by recompiled code. A new MODE1 (the other set of registers)
  counts from the second instruction after the one that writes it: with one more, Thrill Drive's program goes astray while it unpacks its textures.
- `src/recomp/sharc_rec.c`: the SHARC's recompiler: delayed branches, hardware loops, loops until a condition of three instructions ago. What is rare (IDLE, returns from
  interrupts) is left to the interpreter: 2 to 3 % of what runs. Interpreted and recompiled, the pictures are the same, bit for bit.
- `src/recomp/nwk_game.c`: the programs lie packed in the ROMs and the games unpack them while they start. So the launcher runs the board for some seconds, unseen, and
  translates what it then finds in its memory; at run time every function is compared with the memory before it is used.
- `voodoo.c`, `raster.c`: the Voodoo's registers and a software rasteriser, point by point: the reference. `render.c`: the same pipeline as one shader, at any size;
  at 512 x 384 the two differ by the chip's dithering only. The clipping rectangle counts from the origin the program chose, so 384 lines are seen, 16 to 399 of the 400.
- Widescreen: command 3 of the SHARC's lists places a view, with its focal lengths. A view as wide as the screen gets a shorter one across (`board.c`), and the SHARC itself then
  draws, and leaves out, what a wider picture shows. Figures given in points of the screen are narrowed, and in a race moved to the edges, in `render.c`.
- The settings memory begins with the cabinet's name and region (`GN676`, `UAA`) and a sum of them; the program reads there what it runs in.
- Thrill Drive's view from the driver's seat: the car's inside was made for a 4:3 picture. What crosses that picture's sides is cut there and drawn out to the screen's,
  the pillar and the dashboard each along the lines its outline has (`render.c`, `cockpit()`). The models are known by their numbers, table `800d1f18` of the 403's memory.
- Scenery (`scenery.c`): the Racing Jams' function at `80028f68`, Chapter II's at `800298b0`, goes through the course's pieces for a camera's planes and range at `3820`;
  both are given more to see. Thrill Drive's program keeps the pieces of three sections of the road in a table of 256, and `8001f8b0` goes through it. That runs some
  times more for a picture, with tables of our own: the pieces of all the other sections the camera has before it, unless they look small from there.
- Thrill Drive's SHARC cuts everything off at 32000 units, a triangle at a time (memory `28239`): that made mountains grow piece by piece, and most of the work on
  what is far was thrown away. The limit is moved away. The far pieces go through the SHARC once; `render.c` keeps the triangles that come out, takes them back into the
  course's space with the camera at `29c64`, and shows them from the camera of each later picture. A piece is made anew when it is a third nearer, seen from 5 degrees
  aside, or some seconds old, ten in a picture at most. Fog and lightning are taken from what the SHARC draws in the same picture.
- Wheel and pedals: the converter gives 13 bits, a sign and 0 to 4095. When the programs start they take the wheel's place for its middle and the pedals' for their rest, and
  a certain way from there for all of it: Racing Jam 1536 to each side and 1216 for a pedal, Thrill Drive 1700 and 1100. `cobra.c` reads those from their memory, so that
  the player's full lock and floored pedal are the game's, and lets everything rest until they are learnt.
- 60 pictures a second (`between.c`): Thrill Drive's 403 hands the SHARC a list every second frame. The video board's state is kept then, with what its memories held before
  each write. When the picture is done all goes back, and the list is worked through again with each movement and turn half way to where it was in the list before; after
  that the memories are as the game's own picture left them (the 403 reads some of the SHARC's results), and the game runs word for word as without it. A list is one or two
  views, each begun by its camera, and closed pieces after it: each moving one looks for itself in the list before where it should have been from its speed. Where the
  camera jumps nothing is between. A car's smoke goes with the car as a cloud: its puffs come and go. This costs some 0.04 ms a picture.
- The SHARC has 36 MHz, and a picture of Thrill Drive can take it more than two frames: the arcade slows down there. At 60 Hz it is given three times the time, and
  as much as it needs with the longer view.

<p align="center">  
  <img width="100%" alt="Thrill Drive Title" src="logo/thrilldrive_1.png" />
  <img width="100%" alt="Thrill Drive In-game" src="logo/thrilldrive_2.png" />
  <img width="100%" alt="Racing Jam 1998 Title" src="logo/racingjam98_1.png" />
  <img width="100%" alt="Racing Jam 1998 In-game" src="logo/racingjam98_2.png" />
  <img width="100%" alt="Racing Jam: Chapter II Title" src="logo/racingjamch2_1.png" />
  <img width="100%" alt="Racing Jam: Chapter II In-game" src="logo/racingjamch2_2.png" />
</p>

## Filters and Antialiasing (`src/host/`)

- The board filters its textures bilinearly and has smaller copies of none (its OpenGL knows mipmaps; the games never ask for them). That is the default, done
  by the shader straight from the board's texture memory.
- Trilinear and anisotropic (`texcache.c`): ordinary textures with mipmaps, kept by address, size and format, made again when their memory changes.
- MSAA: the picture's buffers have several samples; shapes cut out of a texture (signs, fences, hair) get soft edges through alpha to coverage. FXAA and SMAA (`aa.c`)
  run once a picture, between the scene and the first flat shape after it, so the writing stays sharp. Tests: `ENG_AA=0..5`, `ENG_TEX_FILTER`, `ENG_TEX_ANISO`.
- Recordings (`src/host/rec.c`): the settings memory at the start, the clock, and then every change of the inputs and of those settings the machine feels, by its frame;
  every 600 frames a sum of its memory, by which a playback knows that it is still the same game. Nothing of the PC gets into the machine by another way: the clock runs
  by the machine's own time from the power switch on, and the K001604's register of chance starts the same each time.
- The shapes of the last picture are kept, so a changed filter shows at once while the game stands still (P, then F7 / F8). In Racing Jam DX most of the jagged look
  is inside the textures (the road's lines): antialiasing changes about 1 % of the points, the texture filter four times as many.

<p align="center">  
  <img width="100%" alt="Racing Jam DX antialiasing modes" src="logo/racingjamdx_antialiasing.png" />
</p>

