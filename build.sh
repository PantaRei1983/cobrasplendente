#!/bin/sh
# Linux, for development: ./build.sh makes build/headless and build/headless_nwk (interpreters only); given a game's ROMs (zip or folder) and its disk (CHD or raw; an
# NWK-TR game has none) also build/headless_ID and build/game_ID, recompiled; ID is MAME's name of the game
cd "$(dirname "$0")" && mkdir -p build/lib || exit 1
CC=${CC:-gcc}; C=third_party/libchdr
CHD="-I$C/include -I$C/deps/lzma-26.02/include -I$C/deps/miniz-3.1.2 -I$C/deps/zstd-1.5.7"
F="-std=gnu11 -O2 -g -D_FILE_OFFSET_BITS=64 -Wall -Wno-misleading-indentation -Wno-parentheses -Wno-unused-parameter -Isrc -Iengine $CHD $CFLAGS"
L=build/lib/libchdr.a
if [ ! -f $L ]; then
    $CC -O2 -w -DZ7_ST -DMINIZ_ARCHIVE_APIS $CHD -c $C/unity.c -o build/lib/chd.o && $CC -O2 -w $CHD -c $C/src/libchdr_codec_avhuff.c -o build/lib/avhuff.o && ar rcs $L build/lib/chd.o build/lib/avhuff.o || exit 1
fi
BOARD=$(ls src/*.c | grep -v headless.c)
NWK="$(ls src/nwk/*.c | grep -vE 'render.c|cobra.c|scenery.c|headless.c') src/ppc.c src/ppc_dec.c src/p403.c src/psac.c src/sound.c src/files.c src/games.c"
if [ $# -eq 0 ]; then
    $CC $F $BOARD src/headless.c $L -o ${OUT:-build/headless} -lm && $CC $F $NWK src/nwk/headless.c $L -o build/headless_nwk -lm
    exit
fi
$CC $F src/recomp/*.c $NWK $L -o build/recomp -lm || exit 1
ID=$(build/recomp "$1") || exit 1
G=build/gen_$ID; mkdir -p $G $G.tmp && build/recomp "$1" "${2:--}" $G.tmp || exit 1
for f in $G.tmp/*.c; do                 # only what changed is compiled again
    n=$(basename $f); cmp -s $f $G/$n || cp $f $G/$n
done
printf '%s\n' $G/*.c | xargs -P 2 -I{} sh -c 'o=$(echo {} | sed s/c\$/o/); h="src/ppc_ops.h src/ppc.h"; case {} in *sharc_*) h="src/nwk/sharc_ops.h src/nwk/sharc.h";; esac; if [ ! -f $o ] || [ -n "$(find {} $h -newer $o)" ]; then '"$CC -std=gnu11 -O2 -w -Isrc -Isrc/nwk"' -c {} -o $o; fi' || exit 1
ls src/host/*.c >/dev/null 2>&1 && S="$(pkg-config --cflags sdl2)" || S=
if [ -f $G/sharc_table.c ]; then
    $CC $F -DRECOMPILED $NWK src/nwk/headless.c $G/*.o $L -o build/headless_$ID -lm || exit 1
    HOST=$(ls src/host/*.c | grep -vE 'render_gl.c|texcache.c')
    $CC $F -DRECOMPILED -DNWK $S $NWK src/nwk/render.c src/nwk/cobra.c src/nwk/scenery.c $HOST engine/*.c $G/*.o $L -o build/game_$ID $(pkg-config --libs sdl2) -lGL -lm
else
    $CC $F -DRECOMPILED $BOARD src/headless.c $G/*.o $L -o build/headless_$ID -lm || exit 1
    $CC $F -DRECOMPILED $S $BOARD src/host/*.c engine/*.c $G/*.o $L -o build/game_$ID $(pkg-config --libs sdl2) -lGL -lm
fi
