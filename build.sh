#!/bin/sh
# Linux, for development: build/headless (interpreter only) and, given the ROM folder and the disk image, build/headless_rec (recompiled)
cd "$(dirname "$0")" && mkdir -p build/gen || exit 1
CC=${CC:-gcc}; F="-std=gnu11 -O2 -g -D_FILE_OFFSET_BITS=64 -Wall -Wno-misleading-indentation -Wno-parentheses -Wno-unused-parameter -Isrc $CFLAGS"
if [ $# -lt 2 ]; then exec $CC $F src/*.c -o ${OUT:-build/headless} -lm; fi
mkdir -p build/gen.tmp; $CC $F src/recomp/*.c src/ppc_dec.c -o build/recomp && build/recomp "$1" "$2" build/gen.tmp || exit 1
for f in build/gen.tmp/*.c; do                 # only what changed is compiled again
    n=$(basename $f); cmp -s $f build/gen/$n || cp $f build/gen/$n
done
printf '%s\n' build/gen/*.c | xargs -P 2 -I{} sh -c 'o=$(echo {} | sed s/c\$/o/); if [ ! -f $o ] || [ {} -nt $o ] || [ src/ppc_ops.h -nt $o ] || [ src/ppc.h -nt $o ]; then '"${CC} -std=gnu11 -O2 -w -Isrc"' -c {} -o $o; fi' || exit 1
$CC $F -DRECOMPILED src/*.c build/gen/*.o -o build/headless_rec -lm
