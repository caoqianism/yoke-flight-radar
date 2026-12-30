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
sh tests/build.sh tests/label_test.c main/view.c -lz -o build-host/label_test
build-host/label_test
sh tests/build.sh tests/partial.c main/view.c -O2 -lz -o build-host/partial
if [ -n "${1:-}" ]; then build-host/partial "$1"; fi
sh tests/build.sh tests/edges.c -o build-host/edges
build-host/edges
sh tests/build.sh tests/panel.c main/view.c -O2 -lz -o build-host/panel
build-host/panel
sh tests/build.sh tests/rotation.c -o build-host/rotation
build-host/rotation
sh tests/build.sh tests/traffic.c main/view.c -O2 -lz -o build-host/traffic
build-host/traffic
