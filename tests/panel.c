#define TEST_PARTIAL 1
#include "display.c"
#include <assert.h>

int main(void) {
    const int w = RIGHT - LEFT;
    assert(line_width(&identity, "WWWWWWWW", 1) <= w);
    assert(line_width(&caption, "WWW", 2) + 2 <= 275 - LEFT);
    assert(line_width(&caption, "WWWW", 1) + 3 + line_width(&caption, "T-5:00", 1) <= w);
    assert(line_width(&caption, "WWWW", 1) + 3 + line_width(&caption, "24/24", 1) <= w);
    assert(line_width(&reading, "212.2", 2) + 4 + line_width(&caption, "km", 1) <= w);
    assert(line_width(&reading, "31000", 2) + 4 + line_width(&caption, "m", 1) <= w);
    assert(line_width(&reading, "3704", 2) + 4 + line_width(&caption, "km/h", 1) <= w);
    for (int c = '0'; c <= '9'; ++c) {
        assert(glyph(&reading, c)->width == glyph(&reading, '0')->width);
        assert(glyph(&caption, c)->width == glyph(&caption, '0')->width);
    }
    config_t cfg = {.range_km = 150};
    frame_t f = {.sky = {.count = 1}, .focus = 0};
    f.sky.planes[0] = (aircraft_t){.callsign = "WWWWWWWW", .route = "WWW-WWW", .type = "WWWW",
        .dist_km = 212.13f, .alt_m = 31000, .spd_kmh = 3704};
    display_init(60);
    for (int i = 0; i <= STORAGE_ERROR + 4; i++) {
        f.mode = i > STORAGE_ERROR ? LIVE : (mode_t_radar)i;
        f.focus = i > STORAGE_ERROR ? 0 : -1;
        f.eta_seconds = i == STORAGE_ERROR + 2 ? 300 : -1;
        f.overhead = i == STORAGE_ERROR + 3;
        if (i == STORAGE_ERROR + 4) {
            f.sky.planes[0].alt_m = NO_ALT;
            f.sky.planes[0].spd_kmh = -1;
            f.sky.planes[0].route[0] = 0;
        }
        initialized = false;
        display_frame(&f, &cfg, 74000);
        for (int y = 0; y < LCD_H; ++y)
            for (int x = 241; x < LCD_W; ++x)
                if (x < LEFT || x >= RIGHT) assert(canvas[y * LCD_W + x] == PANEL_BG);
    }
    puts("PASS: panel margins, widest fields and tabular digits");
}
