#include "flight.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static frame_t frame;

static void step(int64_t now, const char *keys, char expected, char alert) {
    frame.mode = LIVE;
    frame.sky = (snapshot_t){.received_ms = now, .count = (int)strlen(keys)};
    for (int i = 0; keys[i]; ++i) {
        aircraft_t *a = &frame.sky.planes[i];
        a->key[0] = keys[i];
        a->hdg = -1;
        a->dist_km = 20 + i;
        if (keys[i] == alert) a->dist_km = 2;
    }
    prepare_frame(&frame, now, 5);
    assert(frame.overhead == (alert != 0));
    if (!expected) {
        assert(frame.focus == -1);
        return;
    }
    assert(frame.focus >= 0 && frame.focus < frame.sky.count);
    assert(frame.sky.planes[frame.focus].key[0] == expected);
}

int main(void) {
    step(27123, "ABC", 'A', 0);
    step(30000, "BAC", 'A', 0);
    step(57122, "BACD", 'A', 0);
    step(57123, "BACD", 'C', 0);
    step(87122, "ABC", 'C', 0);
    step(87123, "ABC", 'A', 0);
    step(90000, "BC", 'B', 0);
    step(90001, "BC", 'C', 'C');
    step(121000, "BC", 'C', 'C');
    step(121001, "BC", 'B', 0);
    step(121002, "", 0, 0);
    step(132000, "B", 'B', 0);
    step(162000, "B", 'B', 0);
    step(162001, "BC", 'C', 0);
    step(162002, "BC", 'C', 0);
    frame.sky.planes[1].age_ms = 19999;
    prepare_frame(&frame, 162003, 5);
    assert(frame.sky.count == 1 && frame.focus == 0 && frame.sky.planes[0].key[0] == 'B');
    step(162004, "BC", 'B', 0);
    frame.sky.planes[1].hdg = 270;
    frame.sky.planes[1].dx_km = 21;
    frame.sky.planes[1].spd_kmh = 756;
    prepare_frame(&frame, 162004, 5);
    assert(frame.focus == 1 && frame.eta_seconds == 100);
    prepare_frame(&frame, 182004, 5);
    assert(frame.mode == STALE && frame.focus == -1);
    step(182005, "CB", 'C', 0);
    step(212004, "CB", 'C', 0);
    step(212005, "CB", 'B', 0);
    puts("PASS: 30-second focus, reordering, departures, alerts, stale data and recovery");
}
