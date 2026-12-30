#define TEST_PARTIAL 1
#include "display.c"
#include "view.h"
#include <assert.h>
static uint16_t actual[LCD_H * LCD_W];
int main(int argc, char **argv) {
    uint8_t pixels[VIEW_BYTES], data[VIEW_MAX];
    assert(argc == 2);
    FILE *fp = fopen(argv[1], "rb");
    assert(fp);
    size_t n = fread(data, 1, sizeof data, fp);
    fclose(fp);
    config_t cfg = {0};
    assert(view_decode(&cfg, data, n, pixels));
    display_init(70);
    unsigned long long tx = 0;
    frame_t f = {.mode = LIVE};
    for (int i = 0; i < 1200; ++i) {
        int t = i * 20 + 3;
        if (i % 350 == 0) {
            make_demo(&f.sky, t, cfg.range_km);
            f.sky.received_ms = t;
            f.sky.epoch = 1798626200 + t / 1000;
        }
        if (i % 350 == 0) demo_edges(&f.sky, cfg.range_km, cfg.circle);
        prepare_frame(&f, t, cfg.alert_km);
        f.focus = i / 250 % f.sky.count;
        f.overhead = i >= 380 && i < 710;
        f.eta_seconds = i >= 760 ? (1200 - i) / 50 : -1;
        display_frame(&f, &cfg, t);
        tx += sent;
        memcpy(actual, canvas, sizeof actual);
        initialized = false;
        display_frame(&f, &cfg, t);
        if (memcmp(canvas, actual, sizeof actual)) {
            for (int j = 0; j < 320 * 240; j++)
                if (actual[j] != canvas[j]) {
                    printf("Mismatch t=%d x=%d y=%d\n", t, j % 320, j / 320);
                    return 1;
                }
        }
    }
    printf("1200 frames pixel exact, %.2f%% SPI payload\n", 100.0 * tx / 1200 / 320 / 240);
}
