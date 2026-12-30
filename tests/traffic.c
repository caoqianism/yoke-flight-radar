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
    // Pujiang underneath the label must not cause a handoff to another flight.
    static const uint8_t town[5+50*18] = {1,40,63,50,18};
    cfg.labels = town;
    strcpy(f.sky.planes[1].callsign,"CGZ7248");
    poses[0] = (pose_t){.x8=63*8,.y8=46*8};
    poses[1] = (pose_t){.x8=33*8,.y8=66*8};
    place_tag(&cfg,&f);
    assert(!poses[0].width && poses[1].width && poses[1].tag_y == 60);
    assert(overlaps(poses[1].tag_x,60,poses[1].width,47,70,52,20));
    // Block all four sides. A label is still mandatory.
    f.sky.count=5;
    poses[1]=(pose_t){.x8=120*8,.y8=120*8};
    poses[0]=(pose_t){.x8=100*8,.y8=120*8};
    poses[2]=(pose_t){.x8=140*8,.y8=120*8};
    poses[3]=(pose_t){.x8=120*8,.y8=100*8};
    poses[4]=(pose_t){.x8=120*8,.y8=140*8};
    place_tag(&cfg,&f);
    assert(poses[1].width && !poses[0].width);
    f.sky.count=2;
    strcpy(f.sky.planes[1].callsign,"WWWWWWWW");
    for (int c=0; c<=1; c++) {
        cfg.circle=c;
        for (int x=15; x<=224; x++) for (int y=15; y<=224; y++) {
            poses[1]=(pose_t){.x8=x*8,.y8=y*8,.side=-1};
            place_tag(&cfg,&f);
            pose_t *p=&poses[1];
            assert(p->width && p->tag_x>=12 && p->tag_x+p->width<=228);
            assert(p->tag_y>=22 && p->tag_y+12<=228);
            assert(!overlaps(p->tag_x,p->tag_y,p->width,x-9,y-9,19,19));
        }
    }
    f.focus=0;
    update_poses(&f,&cfg,68060,true);
    assert(poses[0].width && !poses[1].width);
    puts("PASS: mandatory focus-only tag over towns, clusters and 88200 map positions");
    printf("PASS: 3400 moving frames, max step %d/8 px, bounded correction, stale freeze, invalid heading, raw observations intact\n",maxstep);
}
