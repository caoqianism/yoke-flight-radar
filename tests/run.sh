#!/bin/sh
set -eu
sh tests/build.sh tests/test.c -o build-host/test
python3 -c 'from tools.simulator import sample; import json; print(json.dumps(sample(1800000000)))' | build-host/test
sh tests/build.sh tests/preview.c main/display.c main/view.c -lz -o build-host/preview
for t in 800 10000 110000; do
    build-host/preview "$t" > build-host/frame.rgb565
    test "$(wc -c < build-host/frame.rgb565)" -eq 153600
done
printf 'PASS: 320x240 RGB565 rendering\n'
sh tests/build.sh tests/view_test.c main/view.c -lz -o build-host/view_test
build-host/view_test
