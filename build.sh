#!/bin/sh
# builds the headless test program on Linux
cd "$(dirname "$0")" && mkdir -p build && ${CC:-gcc} -std=gnu11 -O2 -g -D_FILE_OFFSET_BITS=64 -Wall -Wno-misleading-indentation -Wno-parentheses $CFLAGS src/*.c -o ${OUT:-build/headless} -lm
