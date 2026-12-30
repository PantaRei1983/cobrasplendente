#!/bin/bash
# Builds the Windows release from Linux: out/cobrasplendente-windows/ -- the launcher, engine/ (what it needs to build the game on the player's PC: the
# program without the game, two headers, SDL2, fonts) and an empty roms/ -- and its zip. Nothing of the game goes in.
# Needs: zig 0.16.0 (pip install ziglang==0.16.0, or ZIG=/path/to/zig), curl, zip.
#   dist/build-windows.sh            the release
#   dist/build-windows.sh ROMS CHD   also the finished game (out/test/), as the launcher would make it, for tests
set -e
cd "$(dirname "$0")/.."
ZIG=${ZIG:-python3 -m ziglang}
OUT=out; R=$OUT/cobrasplendente-windows; O=$OUT/obj; DL=${DL:-$OUT/dl}
SDL_VER=2.32.10; SDL_SHA=83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2
mkdir -p $O $DL
if [ ! -d $DL/SDL2-$SDL_VER ]; then
    [ -f $DL/sdl.tgz ] || curl -fsSL -o $DL/sdl.tgz https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL2-devel-$SDL_VER-mingw.tar.gz
    echo "$SDL_SHA  $DL/sdl.tgz" | sha256sum -c - >/dev/null
    tar xzf $DL/sdl.tgz -C $DL SDL2-$SDL_VER/x86_64-w64-mingw32 SDL2-$SDL_VER/LICENSE.txt
fi
SDL=$DL/SDL2-$SDL_VER/x86_64-w64-mingw32
C=third_party/libchdr
CHD="-I$C/include -I$C/deps/lzma-26.02/include -I$C/deps/miniz-3.1.2 -I$C/deps/zstd-1.5.7"
CC="$ZIG cc -target x86_64-windows-gnu -mcpu=x86_64_v2"
F="-std=gnu11 -O2 -D_FILE_OFFSET_BITS=64 -Wno-everything -fno-sanitize=undefined -Isrc -Iengine -I$SDL/include -I$SDL/include/SDL2 $CHD -Dmain=SDL_main"
compile() {     # source, extra flags, a name for this way of compiling it: an object, when the source or a header is newer
    local o=$O/$3$(echo "$1" | tr '/' '_' | sed 's/c$/o/')
    if [ ! -f $o ] || [ -n "$(find "$1" src engine third_party logo -newer $o \( -name '*.h' -o -path 'logo/*' -o -path "$1" \) -print -quit)" ]; then echo "  $1" >&2; $CC $F $2 -c "$1" -o $o; fi
    echo $o
}
GAME="$(compile $C/unity.c '-DZ7_ST -DMINIZ_ARCHIVE_APIS') $(compile $C/src/libchdr_codec_avhuff.c)"
for f in $(ls src/*.c | grep -vE 'headless|board.c') src/host/*.c engine/*.c; do GAME="$GAME $(compile $f)"; done
GAME="$GAME $(compile src/board.c -DRECOMPILED)"
rm -f $O/libcobra.a; $ZIG ar rcs $O/libcobra.a $GAME
# the same for the NWK-TR games: another board, the same window and controls
NWK_CORE="$(ls src/nwk/*.c | grep -vE 'render.c|cobra.c|scenery.c|headless.c')"; SHARED="src/ppc.c src/ppc_dec.c src/p403.c src/psac.c src/sound.c src/files.c src/games.c"
NWK="$(compile $C/unity.c '-DZ7_ST -DMINIZ_ARCHIVE_APIS') $(compile $C/src/libchdr_codec_avhuff.c)"
for f in $SHARED engine/*.c $(ls src/host/*.c | grep -vE 'host/host.c|input.c|render_gl.c|texcache.c'); do NWK="$NWK $(compile $f)"; done
for f in $NWK_CORE src/nwk/render.c src/nwk/cobra.c src/nwk/scenery.c src/host/host.c src/host/input.c; do NWK="$NWK $(compile $f '-DNWK -DRECOMPILED' nwk_)"; done
rm -f $O/libnwk.a; $ZIG ar rcs $O/libnwk.a $NWK
SYS="-lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -lsetupapi -ladvapi32 -lshell32 -luser32 -luuid -lcfgmgr32"

(cd dist && $ZIG rc /fo ../$O/icon.res icon.rc)
# the launcher's own: icon, version information, manifest. Its file version is the release's two numbers, the month and the day: 0.20b -> 0,20,12,25
VERSION=$(sed -n 's/^#define VERSION "\([^"]*\)".*/\1/p' src/launcher/work.h)
NUM=$(echo "$VERSION" | sed -E 's/^([0-9]+)\.([0-9]+).*/\1,\2/'),$(date +%-m,%-d)
sed -e "s/@VERSION@/v$VERSION/; s/@NUM@/$NUM/; s/@DATE@/$(date +%F)/; s/@COMMIT@/$(git rev-parse --short HEAD 2>/dev/null || echo source)/" dist/launcher.rc.in > $O/launcher.rc
(cd dist && $ZIG rc /fo ../$O/launcher.res ../$O/launcher.rc)

# --- the launcher and what it takes along
L="$O/launcher.res $(compile $C/unity.c '-DZ7_ST -DMINIZ_ARCHIVE_APIS') $(compile $C/src/libchdr_codec_avhuff.c) $(compile engine/gl_dyn.c) "
for f in $SHARED $NWK_CORE src/launcher/*.c $(ls src/recomp/*.c | grep -v main.c); do          # (with the NWK-TR board: its games unpack their programs themselves)
    L="$L $(compile $f)"; done
rm -rf $R; mkdir -p $R/engine/fonts $R/roms
$CC -s -Wl,--subsystem,windows -o "$R/CobraSplendente.exe" $L $SDL/lib/libSDL2main.a $SDL/lib/libSDL2.a $SYS -lwininet -lcomdlg32
cp $O/libcobra.a $O/libnwk.a $O/icon.res $SDL/lib/libSDL2main.a $SDL/lib/libSDL2.a src/ppc.h src/ppc_ops.h src/nwk/sharc.h src/nwk/sharc_ops.h $R/engine/
cp third_party/fonts/* $R/engine/fonts/
mkdir -p $R/licenses; cp LICENSE THIRD_PARTY.md $R/licenses/; cp engine/LICENSE $R/licenses/engine.txt; cp $C/LICENSE.txt $R/licenses/libchdr.txt; cp third_party/smaa/LICENSE.txt $R/licenses/SMAA.txt; cp $DL/SDL2-$SDL_VER/LICENSE.txt $R/licenses/SDL2.txt; cp third_party/fonts/OFL-Poppins.txt $R/licenses/Poppins.txt
sed "s/@VERSION@/$VERSION/" "dist/READ ME.txt" > "$R/READ ME.txt"
cp recomplauncher.json "$R/"               # how RecompLauncher (and others) set this up, read only from the release
printf 'Racing Jam DX: racjamdx.zip and 676a04.chd\r\nFighting Wu-Shu 2nd!: bujutsu.zip and 645c04.chd\r\nRacing Jam: racingj.zip\r\nRacing Jam, Chapter II: racingj2.zip\r\nThrill Drive: thrilld.zip\r\n' > "$R/roms/put the files here.txt"
(cd $OUT && rm -f cobrasplendente-windows.zip && zip -q -r cobrasplendente-windows.zip cobrasplendente-windows)
ls -la $R $OUT/*.zip

if [ $# -ge 2 ]; then
    T=$OUT/test; mkdir -p $T/fonts $T/roms $OUT/gen; rm -f $OUT/gen/*
    gcc -std=gnu11 -O2 -D_FILE_OFFSET_BITS=64 -w -Isrc $CHD src/recomp/*.c $SHARED $NWK_CORE build/lib/libchdr.a -o $OUT/recomp -lm
    $OUT/recomp "$1" "$2" $OUT/gen
    ls $OUT/gen/*.c | xargs -P 2 -I{} sh -c '[ {}.o -nt {} ] || '"$CC -std=gnu11 -O2 -Wno-everything -fno-sanitize=undefined -Isrc"' -c {} -o {}.o'
    $CC -s -Wl,--subsystem,windows -o $T/$($OUT/recomp "$1").exe $OUT/gen/*.o $O/icon.res $O/libcobra.a $SDL/lib/libSDL2main.a $SDL/lib/libSDL2.a $SYS
    cp third_party/fonts/*.ttf $T/fonts/
    ls -la $T
fi
