#include "view.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    int64_t t = argc > 1 ? atoll(argv[1]) : 800;
    frame_t f = {.mode = DEMO};
    config_t cfg = {.range_km = 45, .alert_km = 5};
    uint8_t pixels[VIEW_BYTES];
    if (argc > 2 && argv[2][0]) {
        uint8_t data[VIEW_MAX + 1];
        FILE *input = fopen(argv[2], "rb");
        if (!input) return 1;
        size_t n = fread(data, 1, sizeof(data), input);
        fclose(input);
        if (!view_decode(&cfg, data, n, pixels)) return 2;
    }
    make_demo(&f.sky, t, cfg.range_km);
    demo_edges(&f.sky, cfg.range_km, cfg.circle);
    prepare_frame(&f, t, cfg.alert_km);
    display_init(60);
    display_frame(&f, &cfg, t);
    return 0;
}
