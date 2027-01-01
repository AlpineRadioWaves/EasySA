#!/bin/sh
# EasySA Lite simulator: builds and runs it, screenshots go to out-lite/.
# The firmware's font files include nanovna.h, which needs ChibiOS: they are
# copied next to a small stand-in that has only the bitmap macros.
set -e
cd "$(dirname "$0")"
mkdir -p build-lite out-lite
cp ../../Font5x7.c ../../Font7x13b.c ../../Font10x14.c ../../numfont20x22.c build-lite/
cat > build-lite/nanovna.h <<'H'
/* PC simulator: what the font files need from nanovna.h */
#define _BMP8(d)  ((d)&0xFF)
#define _BMP16(d) (((d)>>8)&0xFF), ((d)&0xFF)
#define wFONT_GET_WIDTH(ch)  (14-(x10x14_bits[(ch-wFONT_START_CHAR)*2*wFONT_GET_HEIGHT+1]&0x7))
H
gcc -O1 -Wall -Wextra -I../../ez/lite -o build-lite/ezl_sim ezl_sim.c ../../ez/lite/ezl_screens.c \
    ../../ez/lite/ezl_gfx.c ../../ez/lite/ezl_wf.c build-lite/Font5x7.c build-lite/Font7x13b.c \
    build-lite/Font10x14.c build-lite/numfont20x22.c -lm
./build-lite/ezl_sim
