#!/bin/sh
# Linux, for development: ./build.sh makes build/headless (interpreter only); given the ROMs (zip or folder) and the disk (CHD or raw), also
# build/headless_rec and build/racingjam, recompiled
cd "$(dirname "$0")" && mkdir -p build/gen build/gen.tmp build/lib || exit 1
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
$CC $F src/recomp/*.c src/ppc_dec.c src/files.c $L -o build/recomp -lm && build/recomp "$1" "$2" build/gen.tmp || exit 1
for f in build/gen.tmp/*.c; do                 # only what changed is compiled again
    n=$(basename $f); cmp -s $f build/gen/$n || cp $f build/gen/$n
done
printf '%s\n' build/gen/*.c | xargs -P 2 -I{} sh -c 'o=$(echo {} | sed s/c\$/o/); if [ ! -f $o ] || [ {} -nt $o ] || [ src/ppc_ops.h -nt $o ] || [ src/ppc.h -nt $o ]; then '"$CC -std=gnu11 -O2 -w -Isrc"' -c {} -o $o; fi' || exit 1
$CC $F -DRECOMPILED $BOARD src/headless.c build/gen/*.o $L -o build/headless_rec -lm || exit 1
ls src/host/*.c >/dev/null 2>&1 && $CC $F -DRECOMPILED $(pkg-config --cflags sdl2) $BOARD src/host/*.c engine/*.c build/gen/*.o $L -o build/racingjam $(pkg-config --libs sdl2) -lGL -lm
