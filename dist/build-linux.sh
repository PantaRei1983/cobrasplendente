#!/bin/bash
# Builds the Linux release (x86-64): out/cobrasplendente-linux/ -- the launcher, engine/ (what it needs to build the game on the player's PC: the program
# without the game, two headers, SDL2, fonts) and an empty roms/ --, the same as cobrasplendente-linux.tar.gz and as one file,
# CobraSplendente-x86_64.AppImage (dist/AppRun). Nothing of the game goes in.
# One package for every distribution of today and the Steam Deck: all is compiled for glibc 2.28 (2018), SDL2 is inside the programs and takes X11, Wayland,
# PulseAudio, ALSA and udev from the system when it runs, and OpenGL is loaded then too (engine/gl_dyn.c).
# Needs: zig 0.16.0 (pip install ziglang==0.16.0, or ZIG=/path/to/zig), cmake, ninja, curl, mksquashfs (squashfs-tools), python3, and the headers SDL2 is built with. Debian, Ubuntu:
#   libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxfixes-dev libxss-dev libwayland-dev wayland-protocols libxkbcommon-dev libdecor-0-dev
#   libegl-dev libgl-dev libpulse-dev libasound2-dev libudev-dev libdbus-1-dev
#   dist/build-linux.sh            the release
#   dist/build-linux.sh ROMS CHD   also the finished game (out/test-linux/), as the launcher would make it, for tests
set -e
cd "$(dirname "$0")/.."
ZIG=${ZIG:-$(python3 -c 'import ziglang, os; print(os.path.join(os.path.dirname(ziglang.__file__), "zig"))')}
OUT=out; R=$OUT/cobrasplendente-linux; O=$OUT/obj-linux; DL=${DL:-$OUT/dl}
FOR="-target x86_64-linux-gnu.2.28 -mcpu=x86_64_v2"            # as in src/launcher/work.c
SDL_VER=2.32.10; SDL_SHA=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
SDL=$PWD/$DL/sdl-linux
mkdir -p $O $DL
if [ ! -f $SDL/lib/libSDL2.a ]; then
    [ -f $DL/sdl-src.tgz ] || curl -fsSL -o $DL/sdl-src.tgz https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL2-$SDL_VER.tar.gz
    echo "$SDL_SHA  $DL/sdl-src.tgz" | sha256sum -c - >/dev/null
    mkdir -p $SDL/bin $SDL/system $SDL/lib $SDL/include
    tar xzf $DL/sdl-src.tgz -C $SDL
    # the system's headers of these libraries only: its C library's would hide zig's older one
    for h in X11 GL EGL KHR GLES GLES2 GLES3 xkbcommon pulse alsa asoundlib.h libudev.h; do [ -e /usr/include/$h ] && ln -sfn /usr/include/$h $SDL/system/$h; done
    for h in /usr/include/wayland*.h; do ln -sfn $h $SDL/system/; done
    printf '#!/bin/sh\nexec %s cc %s "$@"\n' "$ZIG" "$FOR" > $SDL/bin/cc
    for t in ar ranlib; do printf '#!/bin/sh\nexec %s %s "$@"\n' "$ZIG" $t > $SDL/bin/$t; done
    chmod +x $SDL/bin/*
    M=$(gcc -print-multiarch 2>/dev/null || true)
    cmake -G Ninja -S $SDL/SDL2-$SDL_VER -B $SDL/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=$SDL/bin/cc -DCMAKE_AR=$SDL/bin/ar -DCMAKE_RANLIB=$SDL/bin/ranlib \
        -DCMAKE_C_FLAGS="-isystem $SDL/system -fno-sanitize=undefined" -DCMAKE_C_IMPLICIT_INCLUDE_DIRECTORIES=/usr/include ${M:+-DCMAKE_LIBRARY_ARCHITECTURE=$M -DCMAKE_LIBRARY_PATH=/usr/lib/$M} \
        -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF -DSDL_RPATH=OFF -DSDL_KMSDRM=OFF -DSDL_PIPEWIRE=OFF -DSDL_JACK=OFF -DSDL_ESD=OFF -DSDL_NAS=OFF -DSDL_ARTS=OFF -DSDL_SNDIO=OFF -DSDL_OSS=OFF \
        -DSDL_LIBSAMPLERATE=OFF -DSDL_IBUS=OFF > $SDL/cmake.log
    for w in X11 X11_XCURSOR X11_XINPUT X11_XRANDR WAYLAND PULSEAUDIO ALSA LIBUDEV DBUS; do grep -qE "^--   SDL_$w +\(.*\): ON" $SDL/cmake.log || { echo "SDL2 would be without $w: its headers are missing"; exit 1; }; done
    ninja -C $SDL/build > $SDL/ninja.log
    cp -r $SDL/SDL2-$SDL_VER/include $SDL/include/SDL2; cp $SDL/build/include-config-release/SDL2/SDL_config.h $SDL/include/SDL2/
    cp $SDL/build/libSDL2.a $SDL/lib/
fi
C=third_party/libchdr
CHD="-I$C/include -I$C/deps/lzma-26.02/include -I$C/deps/miniz-3.1.2 -I$C/deps/zstd-1.5.7"
CC="$ZIG cc $FOR"
F="-std=gnu11 -O2 -D_FILE_OFFSET_BITS=64 -DENG_GL_DYN -Wno-everything -fno-sanitize=undefined -Isrc -Iengine -I$SDL/include -I$SDL/include/SDL2 $CHD -isystem $SDL/system"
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
SYS="-lm -ldl -lpthread"

# --- the launcher and what it takes along
VERSION=$(sed -n 's/^#define VERSION "\([^"]*\)".*/\1/p' src/launcher/work.h)
L="$(compile $C/unity.c '-DZ7_ST -DMINIZ_ARCHIVE_APIS') $(compile $C/src/libchdr_codec_avhuff.c) $(compile engine/gl_dyn.c) "
for f in $SHARED $NWK_CORE src/launcher/*.c $(ls src/recomp/*.c | grep -v main.c); do          # (with the NWK-TR board: its games unpack their programs themselves)
    L="$L $(compile $f)"; done
rm -rf $R; mkdir -p $R/engine/fonts $R/roms $R/licenses
$CC -s -o $R/CobraSplendente $L $SDL/lib/libSDL2.a $SYS
cp dist/CobraSplendente.sh $R/
cp $O/libcobra.a $O/libnwk.a $SDL/lib/libSDL2.a src/ppc.h src/ppc_ops.h src/nwk/sharc.h src/nwk/sharc_ops.h $R/engine/
cp third_party/fonts/* $R/engine/fonts/
cp dist/icon.bmp $R/engine/                 # the windows' icon
cp LICENSE THIRD_PARTY.md $R/licenses/; cp engine/LICENSE $R/licenses/engine.txt; cp $C/LICENSE.txt $R/licenses/libchdr.txt; cp third_party/smaa/LICENSE.txt $R/licenses/SMAA.txt; cp $SDL/SDL2-$SDL_VER/LICENSE.txt $R/licenses/SDL2.txt; cp third_party/fonts/OFL-Poppins.txt $R/licenses/Poppins.txt
# the notes: a beginning of its own, then the same as on Windows
{ sed "s/@VERSION@/$VERSION/" dist/README-linux.txt; sed -n '/^KEYS, IN ALL THE GAMES/,$p' "dist/READ ME.txt" | tr -d '\r'; } > "$R/READ ME.txt"
cp recomplauncher.json $R/                 # how RecompLauncher (and others) set this up, read only from the release
printf 'Racing Jam DX: racjamdx.zip and 676a04.chd\nFighting Wu-Shu 2nd!: bujutsu.zip and 645c04.chd\nRacing Jam: racingj.zip\nRacing Jam, Chapter II: racingj2.zip\nThrill Drive: thrilld.zip\n' > "$R/roms/put the files here.txt"
find $R -type f -exec chmod 644 {} +; chmod 755 $R/CobraSplendente $R/CobraSplendente.sh
# which engine this is: AppRun copies it anew when it is another one
(cd $R/engine && find . -type f | LC_ALL=C sort | xargs sha256sum | sha256sum | cut -c1-64) > $OUT/stamp.txt; mv $OUT/stamp.txt $R/engine/stamp.txt; chmod 644 $R/engine/stamp.txt
tar -C $OUT --format=ustar --owner=0 --group=0 --numeric-owner --sort=name -cf - cobrasplendente-linux | gzip -9n > $OUT/cobrasplendente-linux.tar.gz

# --- the AppImage: the AppImage project's own beginning, linked statically (it needs no libfuse2), and the folder as a squashfs behind it
RUN_VER=20251108; RUN_SHA=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d; RUN=$DL/runtime-$RUN_VER
[ -f $RUN ] || curl -fsSL -o $RUN https://github.com/AppImage/type2-runtime/releases/download/$RUN_VER/runtime-x86_64
echo "$RUN_SHA  $RUN" | sha256sum -c - >/dev/null
A=$OUT/CobraSplendente.AppDir; I=$OUT/CobraSplendente-x86_64.AppImage
rm -rf $A; cp -r $R $A
cp dist/AppRun dist/cobrasplendente.desktop $A/; cp dist/icon.png $A/cobrasplendente.png; ln -s cobrasplendente.png $A/.DirIcon; cp dist/AppImage-runtime.txt $A/licenses/
chmod 755 $A/AppRun; chmod 644 $A/*.desktop $A/*.png $A/licenses/*
rm -f $OUT/squash; # (blocks of 1 MB: with the usual 128 KB, and with gzip, Microsoft Defender took v0.50b for a trojan, "Wacatac.B!ml", a guess of its machine learning)
mksquashfs $A $OUT/squash -root-owned -noappend -comp zstd -Xcompression-level 15 -b 1M -quiet -no-progress
cat $RUN $OUT/squash > $I; chmod 755 $I; rm -f $OUT/squash
ls -la $R $OUT/cobrasplendente-linux.tar.gz $I

if [ $# -ge 2 ]; then
    T=$OUT/test-linux; mkdir -p $T/fonts $T/roms $T/engine $OUT/gen; rm -f $OUT/gen/*
    [ -f build/lib/libchdr.a ] || ./build.sh
    gcc -std=gnu11 -O2 -D_FILE_OFFSET_BITS=64 -w -Isrc $CHD src/recomp/*.c $SHARED $NWK_CORE build/lib/libchdr.a -o $OUT/recomp -lm
    $OUT/recomp "$1" "$2" $OUT/gen
    ls $OUT/gen/*.c | xargs -P 2 -I{} sh -c '[ {}.o -nt {} ] || '"$CC -std=gnu11 -O2 -Wno-everything -fno-sanitize=undefined -Isrc"' -c {} -o {}.o'
    $CC -s -o $T/$($OUT/recomp "$1") $OUT/gen/*.o $O/libcobra.a $SDL/lib/libSDL2.a $SYS
    cp third_party/fonts/*.ttf $T/fonts/; cp $R/engine/icon.bmp $T/engine/
    ls -la $T
fi
