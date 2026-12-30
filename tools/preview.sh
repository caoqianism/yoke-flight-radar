#!/bin/sh
# Recreate the README motion preview from actual firmware draw calls.
set -eu
sh tests/build.sh tests/preview.c main/display.c main/view.c -lz -o build-host/preview
for t in $(seq 34000 100 38900); do
    build-host/preview "$t" "${1:-}"
done | ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb565be -s 320x240 -framerate 10 -i pipe:0 \
    -filter_complex 'scale=640:480:flags=neighbor,split[x][y];[x]palettegen[p];[y][p]paletteuse=dither=none' \
    -loop 0 docs/radar.gif
