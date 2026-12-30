#include "view.h"
#include <stdio.h>
#include <assert.h>
int main(int argc, char **argv) {
    assert(argc == 2);
    uint8_t pixels[VIEW_BYTES], data[VIEW_MAX];
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    size_t n = fread(data, 1, sizeof data, file);
    fclose(file);
    config_t cfg = {0};
    assert(view_decode(&cfg, data, n, pixels));
    display_init(60);
    for (int ms = 0; ms < 6000; ms += 20) {
        frame_t f = {.mode = DEMO};
        make_demo(&f.sky, ms, cfg.range_km);
        demo_edges(&f.sky, cfg.range_km, cfg.circle);
        prepare_frame(&f, ms, cfg.alert_km);
        display_frame(&f, &cfg, ms);
    }
}
