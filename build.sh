#!/bin/sh
# Linux, for development: ./build.sh makes build/headless (interpreter only); given the ROMs (zip or folder) and the disk (CHD or raw), also
# build/headless_ID and build/game_ID, recompiled; ID is MAME's name of the game
cd "$(dirname "$0")" && mkdir -p build/lib || exit 1
CC=${CC:-gcc}; C=third_party/libchdr
CHD="-I$C/include -I$C/deps/lzma-26.02/include -I$C/deps/miniz-3.1.2 -I$C/deps/zstd-1.5.7"
F="-std=gnu11 -O2 -g -D_FILE_OFFSET_BITS=64 -Wall -Wno-misleading-indentation -Wno-parentheses -Wno-unused-parameter -Isrc -Iengine $CHD $CFLAGS"
L=build/lib/libchdr.a
if [ ! -f $L ]; then
    $CC -O2 -w -DZ7_ST -DMINIZ_ARCHIVE_APIS $CHD -c $C/unity.c -o build/lib/chd.o && $CC -O2 -w $CHD -c $C/src/libchdr_codec_avhuff.c -o build/lib/avhuff.o && ar rcs $L build/lib/chd.o build/lib/avhuff.o || exit 1
fi
BOARD=$(ls src/*.c | grep -v headless.c)
$CC $F $BOARD src/headless.c $L -o ${OUT:-build/headless} -lm || exit 1
[ $# -lt 2 ] && exit 0
$CC $F src/recomp/*.c src/ppc_dec.c src/files.c src/games.c $L -o build/recomp -lm || exit 1
ID=$(build/recomp "$1") && G=build/gen_$ID && mkdir -p $G $G.tmp && build/recomp "$1" "$2" $G.tmp || exit 1
for f in $G.tmp/*.c; do                 # only what changed is compiled again
    n=$(basename $f); cmp -s $f $G/$n || cp $f $G/$n
done
printf '%s\n' $G/*.c | xargs -P 2 -I{} sh -c 'o=$(echo {} | sed s/c\$/o/); if [ ! -f $o ] || [ {} -nt $o ] || [ src/ppc_ops.h -nt $o ] || [ src/ppc.h -nt $o ]; then '"$CC -std=gnu11 -O2 -w -Isrc"' -c {} -o $o; fi' || exit 1
$CC $F -DRECOMPILED $BOARD src/headless.c $G/*.o $L -o build/headless_$ID -lm || exit 1
ls src/host/*.c >/dev/null 2>&1 && $CC $F -DRECOMPILED $(pkg-config --cflags sdl2) $BOARD src/host/*.c engine/*.c $G/*.o $L -o build/game_$ID $(pkg-config --libs sdl2) -lGL -lm
