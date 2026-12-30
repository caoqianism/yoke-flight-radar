#include "view.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>

static void seal(uint8_t *packet, size_t n) {
    uint32_t crc = (uint32_t)crc32(0, packet, n - 4);
    memcpy(packet + n - 4, &crc, 4);
}

int main(void) {
    uint8_t raw[MAP_BYTES] = {0}, pixels[VIEW_BYTES];
    uint8_t bytes[VIEW_MAX] = "YK02";
    raw[133] = 0x7f;
    bytes[12] = 45;
    bytes[13] = 4;
    bytes[14] = 5;
    uLongf length = VIEW_MAX - 20;
    assert(compress(bytes + 16, &length, raw, sizeof(raw)) == Z_OK);
    size_t n = length + 20;
    seal(bytes, n);
    config_t cfg = {0};
    assert(view_decode(&cfg, bytes, n, pixels));
    assert(!cfg.circle && cfg.map && cfg.alert_km == 5 && cfg.range_km == 45);
    assert(!memcmp(raw, pixels, sizeof(raw)));
    bytes[13] ^= 1;
    assert(!view_decode(&cfg, bytes, n, pixels));
    seal(bytes, n);
    assert(view_decode(&cfg, bytes, n, pixels) && cfg.circle);
    bytes[16] = 0;
    seal(bytes, n);
    assert(!view_decode(&cfg, bytes, n, pixels));
    bytes[13] = 2;
    seal(bytes, 20);
    assert(view_decode(&cfg, bytes, 20, pixels) && !cfg.map && cfg.hide_trail);
    assert(!view_decode(&cfg, bytes, 19, pixels));
    snapshot_t s;
    const char *corner =
        "{\"ts\":1800000000,\"ac\":[[\"01\",\"JET\",\"AAA>BBB\",\"A321\",40,-40,0,700,100]]}";
    assert(parse_feed(corner, &cfg, &s) && s.relative && s.count == 1);
    assert(!strcmp(s.planes[0].route, "AAA-BBB"));
    frame_t f = {.mode = LIVE, .sky = s};
    prepare_frame(&f, 40000, 5);
    assert(f.sky.count == 1 && f.mode == LIVE);
    prepare_frame(&f, 75000, 5);
    assert(!f.sky.count && f.mode == STALE);
    cfg.circle = true;
    assert(parse_feed(corner, &cfg, &s) && s.count == 0);
    make_demo(&s, 110000, 45);
    f = (frame_t){.mode = DEMO, .sky = s};
    prepare_frame(&f, 110000, 0);
    assert(!f.overhead && f.eta_seconds < 0);
    puts("PASS: map compression, checksum, shape, alerts and relay age");
}
