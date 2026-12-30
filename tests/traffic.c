#define TEST_PARTIAL 1
#include "display.c"
#include <assert.h>

static uint16_t captured[LCD_H * LCD_W];
int main(void) {
    config_t cfg = {.range_km=45};
    frame_t f = {.mode=LIVE, .focus=0, .sky={.relative=true, .count=2}};
    f.sky.planes[0] = (aircraft_t){.key="A",.callsign="JET123",.dx_km=-12,.dy_km=-7,
                                   .alt_m=3210,.spd_kmh=720,.hdg=90,.dist_km=13.9};
    f.sky.planes[1] = (aircraft_t){.key="B",.callsign="JET456",.dx_km=11,.dy_km=-7,
                                   .alt_m=3000,.spd_kmh=400,.hdg=-1};
    display_init(60);
    display_frame(&f,&cfg,0);
    int x = poses[0].x8, b = poses[1].x8;
    int maxstep = 0;
    assert(poses[0].width && !poses[1].width);
    for (int t = 20; t <= 68000; t+=20) {
        if (t == 31600) {
            f.sky.received_ms = 30000;
            f.sky.planes[0].dx_km = -5.5;
        }
        snapshot_t sky = f.sky;
        display_frame(&f,&cfg,t);
        assert(!memcmp(&sky,&f.sky,sizeof sky));
        assert(poses[1].x8 == b);
        int d = abs(x-poses[0].x8);
        if (d > maxstep) maxstep = d;
        x = poses[0].x8;
        if (t == 30000) assert(x == clamp8(120 - 6 * 107.f / 45));
        if (t >= 65000) assert(x == clamp8(120 + 1.5f * 107 / 45));
        assert(poses[0].width && !poses[1].width);
        memcpy(captured,canvas,sizeof canvas);
        initialized = false;
        display_frame(&f,&cfg,t);
        assert(!memcmp(captured,canvas,sizeof canvas));
    }
    assert(maxstep <= 2);
    f.focus = 1;
    display_frame(&f,&cfg,68020);
    assert(!poses[0].width && poses[1].width);
    printf("PASS: 3400 moving frames, max step %d/8 px, bounded correction, stale freeze, invalid heading, raw observations intact\n",maxstep);
}
