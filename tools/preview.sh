#!/bin/sh
# Render one six-second turn with the firmware and synthetic traffic.
set -eu
sh tests/build.sh tests/motion.c main/display.c main/view.c -O2 -lz -o build-host/motion
build-host/motion "$1" > build-host/demo.rgb565
# Expand ST7789 big-endian RGB565 before scaling to preserve channel order.
cc -std=c11 -O2 tools/rgb565.c -o build-host/rgb565
build-host/rgb565 < build-host/demo.rgb565 |
    ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s 320x240 -framerate 50 -i pipe:0 \
    -filter_complex 'scale=640:480:flags=neighbor,split[x][y];[x]palettegen[p];[y][p]paletteuse=dither=none' \
    -loop 0 docs/radar.gif
