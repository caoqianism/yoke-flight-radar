#include "flight.h"
#include <stdlib.h>

int main(int argc, char **argv) {
    int64_t t = argc > 1 ? atoll(argv[1]) : 800;
    frame_t f = {.mode = DEMO};
    config_t cfg = {.range_km = 45};
    make_demo(&f.sky, t, cfg.range_km);
    prepare_frame(&f, t);
    display_init(60);
    display_frame(&f, &cfg, t);
    return 0;
}
