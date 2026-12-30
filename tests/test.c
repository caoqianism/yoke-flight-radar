#include "flight.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <assert.h>

int main(void) {
    config_t cfg = {.range_km = 45};
    snapshot_t s, prev;
    frame_t f;
    assert(!config_parse("{}", &cfg));
    assert(!config_parse("[[[[[[[[[[]]]]]]]]]]", &cfg));
    const char *config =
        "{\"ssid\":\"TEST\",\"password\":\"test-only\",\"url\":\"http://receiver/data/aircraft.json\","
        "\"lat\":0,\"lon\":0,\"range\":45,\"utc_minutes\":480,\"brightness\":65}";
    assert(config_parse(config, &cfg));
    assert(cfg.range_km == 45 && cfg.brightness == 65 && cfg.lat == 0);
    assert(!parse_feed("null", &cfg, &s));
    assert(!parse_feed("{\"aircraft\":[]}", &cfg, &s));
    assert(!parse_feed("{\"now\":1800000000,\"aircraft\":[{} ,]}", &cfg, &s));
    assert(!parse_feed("{\"now\":1800000000,\"aircraft\":[]}junk", &cfg, &s));
    assert(parse_feed("{\"aircraft\":[],\"now\":1800000000}", &cfg, &s) && !s.count);
    assert(parse_feed(
        "{\"ts\":1800000000,\"ac\":[[\"test00001\",\"T001\",\"YIW-CAN\",\"A321\",3,-4,90,3000,512]]}",
        &cfg, &s));
    assert(s.count == 1 && s.planes[0].dist_km == 5 && s.planes[0].alt_m == 3000 &&
           !strcmp(s.planes[0].route, "YIW-CAN"));
    const char *sample =
        "{\"now\":1800000000.5,\"messages\":44,\"aircraft\":["
        "{\"hex\":\"abc321\",\"lat\":0,\"lon\":0.15,\"seen_pos\":0,\"alt_baro\":10000,\"track\":270,"
        "\"gs\":200,\"flight\":\" T123   \"},"
        "{\"hex\":\"abc322\",\"lat\":0.01,\"lon\":0,\"seen_pos\":0},"
        "{\"hex\":\"abc323\",\"lat\":0,\"lon\":0,\"seen_pos\":0,\"alt_baro\":\"ground\"},"
        "{\"hex\":\"abc324\",\"lat\":0,\"lon\":0,\"seen_pos\":21},"
        "{\"hex\":\"abc325\",\"lat\":0,\"lon\":3,\"seen_pos\":1},"
        "{\"hex\":\"abc326\",\"lat\":0,\"lon\":null,\"seen_pos\":1},"
        "{\"hex\":\"abc322\",\"lat\":0,\"lon\":0,\"seen_pos\":0}]}";
    assert(parse_feed(sample, &cfg, &s) && s.count == 2);
    assert(s.planes[0].dy_km < 0 && s.planes[0].hdg == -1 && s.planes[0].alt_m == NO_ALT);
    assert(fabs(s.planes[1].dx_km - 16.68) < .02 && !strcmp(s.planes[1].callsign, "T123"));
    assert(s.planes[1].spd_kmh == 370 && s.planes[1].alt_m == 3048);
    f = (frame_t){.mode = LIVE, .sky = s};
    prepare_frame(&f, 0, 5);
    assert(f.overhead && f.focus == 0);
    f.sky.planes[0].age_ms = 19999;
    prepare_frame(&f, 10, 5);
    assert(!f.overhead && f.eta_seconds == 163 && f.sky.count == 1);
    prepare_frame(&f, 20000, 5);
    assert(f.focus == -1 && f.mode == STALE && !f.sky.count);
    for (int i = 0; i < 32; i++) {
        prev = s;
        s.epoch += 4;
        s.planes[0].dx_km += .5;
        remember_trails(&s, &prev);
    }
    assert(s.planes[0].trail_n == TRAIL_LEN);
    cfg.lon = 179.99;
    assert(parse_feed("{\"now\":1800000000,\"aircraft\":[{\"hex\":\"123abc\",\"lat\":0,\"lon\":-179.99,"
                      "\"seen_pos\":1}]}",
                      &cfg, &s));
    assert(s.count == 1 && fabs(s.planes[0].dx_km - 2.224) < .01);
    cfg.lon = 0;
    char many[8192];
    int n = snprintf(many, sizeof(many), "{\"now\":1800000000,\"aircraft\":[");
    for (int i = 50; i > 0; i--)
        n += snprintf(many + n, sizeof(many) - n,
                      "{\"hex\":\"%06x\",\"lat\":0,\"lon\":%.4f,\"seen_pos\":0}%s", i, i * .001,
                      i > 1 ? "," : "");
    strcpy(many + n, "]}");
    assert(parse_feed(many, &cfg, &s) && s.count == 24 && !strcmp(s.planes[0].key, "000001"));
    assert(!strcmp(s.planes[23].key, "000018"));
    make_demo(&s, 110000, 45);
    f = (frame_t){.mode = DEMO, .sky = s};
    prepare_frame(&f, 110000, 5);
    assert(f.overhead && f.sky.simulation && f.sky.count == 9);
    char buf[MAX_FEED + 1];
    size_t len = fread(buf, 1, MAX_FEED, stdin);
    buf[len] = 0;
    assert(parse_feed(buf, &cfg, &s) && s.simulation && s.count == 8);
    puts("PASS: configuration, feed, units, projection, priority, expiration, history, limits, "
         "simulator");
}
