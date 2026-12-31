COBRASPLENDENTE v@VERSION@ - A STATIC RECOMPILATION OF KONAMI'S COBRA AND NWK-TR ARCADE HARDWARE FOR LINUX (x86-64)

RACING JAM DX and FIGHTING WU-SHU 2ND! (Konami, 1997), RACING JAM, RACING JAM: CHAPTER II and THRILL DRIVE (Konami, 1998) ON LINUX
=============================================================================

THE LINUX VERSION IS NEW AND ITS AUTHOR HAS NOT TRIED IT ON A PC OF HIS OWN. Something wrong? Open an issue, with your distribution, your graphics card
and the .log file beside the game: https://github.com/PantaRei1983/cobrasplendente/issues

What you need: a 64-bit (x86-64) distribution of 2019 or later, a graphics card with OpenGL 3, about 1 GB free while a game is built, curl or wget
(there on nearly every distribution), and MAME's files
  Racing Jam DX          racjamdx.zip (the boot ROMs) and 676a04.chd (the hard disk)
  Fighting Wu-Shu 2nd!   bujutsu.zip and 645c04.chd
  Racing Jam             racingj.zip       Racing Jam: Chapter II   racingj2.zip       Thrill Drive   thrilld.zip     (these three have no disk)
One game alone is fine too.

THE RIGHT FILES (the three zips without a disk: the list is on the project's page)
  racjamdx.zip   676a01.33d  CRC 1e6238f1     676a02.24r  CRC 371978ed     676a03.u17  CRC 66f77cbd
  bujutsu.zip    645a01.33d  CRC cb1a8683     645a02.24r  CRC 7d1c31bd     645a03.u17  CRC 086abd0b
  676a04.chd     SHA-1 8e89d3e5099e871b99fccba13adaa3cf8a6b71f0
  645c04.chd     SHA-1 c0aabe69f6eb4e4cf748d606ae50674297af6a04
  A CHD's SHA-1 is written inside it: MAME's "chdman info -i 676a04.chd" shows it. The checksum of the file itself is another number.
  The launcher checks all this by itself and refuses a wrong file. Leave the zips and the CHDs as they are, do not unpack them.

1. The .tar.gz: unpack this folder somewhere in your home folder.
   The AppImage: put it in a folder of your own, make it executable (its Properties, or chmod +x) and start it. It makes a folder CobraSplendente beside itself:
   that is "this folder" below.
2. Put the files in the roms folder (or drop them on the launcher's window: it knows which game they are of).
3. Start CobraSplendente (or the AppImage). If a double click does nothing, the program that unpacked it lost the mark that makes it a program: in a terminal, in this folder,
       sh CobraSplendente.sh
   Choose the game at the top and press "Build the game". It downloads a C compiler (98 MB, once), translates the game's own programs and compiles them:
   a few minutes. Nothing is installed in the system. At the end it asks whether to delete the temporary files; if you are going to build another game too,
   keep them until then: the compiler is among them.
4. Press Play. From then on the games (RacingJamDX, FightingWuShu2nd, RacingJam, RacingJam2, ThrillDrive) can be started by themselves; they read the files where they are, so keep them.
The "Choose..." buttons need kdialog (KDE) or zenity (GNOME and others). Without them drop the files on the window, or use the roms folder.
STEAM DECK: do all this in the desktop mode. Then "Add a non-Steam game" in Steam, with one of the games, and it is there in the gaming mode.
WITH RECOMPLAUNCHER: its Easy Setup does steps 2 and 3. Choose the folder with your MAME files (those of one game are enough) and press Set Up; Play
then starts the game at once. For another game later, put its files in the same folder and set up again.
The launcher's window can have any size; F11 or its button fills the screen, Esc comes back. It opens again as it was left (CobraSplendente.cfg).

A NEW VERSION: press "Check for updates", under the launcher's version. It asks GitHub, and if there is a newer one downloads it, puts it in the old one's place
and starts again; your files, settings and games stay. Then press "Update the game", for each game. By hand: unpack the new .tar.gz over the old folder, or put the new AppImage in the
place of the old one.

A wheel that does not answer, or has no force: the kernel needs a driver for it (new-lg4ff, hid-fanatecff, ...) and you the right to use it (its udev rules).

