#include "flight.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static frame_t f;
static config_t cfg = {.range_km = 45};
static void load(const char *rows, int age) {
    char payload[2048];
    snprintf(payload, sizeof payload, "{\"ts\":1800000000,\"ac\":[%s]}", rows);
    assert(parse_feed(payload, &cfg, &f.sky));
    f.mode = LIVE;
    prepare_frame(&f, age, 5);
}
int main(void) {
    load("[\"A\",\"TESTIN\",null,null,55,10,270,3000,720],[\"B\",\"TESTOUT\",null,null,5,-35,0,4000,"
         "720]",
         0);
    assert(f.sky.count == 1 && f.sky.n_edges == 2 && f.edge_mask == 3);
    assert(f.sky.edges[0].inbound && f.sky.edges[0].x == 235 && f.sky.edges[0].due_ms == 50000);
    assert(!f.sky.edges[1].inbound && f.sky.edges[1].y == 5);
    prepare_frame(&f, 50000, 5);
    assert(!f.edge_mask);
    load("[\"A\",\"FAR\",null,null,75,5,270,3000,720]", 0);
    assert(!f.sky.count && !f.edge_mask);
    prepare_frame(&f, 31000, 5);
    assert(f.edge_mask == 1);
    prepare_frame(&f, 76000, 5);
    assert(!f.edge_mask && f.mode == STALE);
    load("[\"A\",\"AWAY\",null,null,46,0,90,1000,720],[\"B\",\"MISS\",null,null,50,46,270,5000,720],["
         "\"C\",\"NOHDG\",null,null,46,10,null,3000,720]",
         0);
    assert(!f.edge_mask && !f.sky.count);
    cfg.circle = true;
    load("[\"A\",\"CIRCLE\",null,null,0,50,0,1000,360],[\"B\",\"GLANCE\",null,null,45,10,0,4000,800]",
         0);
    assert(f.edge_mask == 1 && f.sky.edges[0].inbound && f.sky.edges[0].due_ms == 50000);
    load("[\"A\",\"EXIT\",null,null,0,40,180,3000,360]", 0);
    assert(f.edge_mask == 1 && !f.sky.edges[0].inbound);
    cfg.circle = false;
    assert(parse_feed("{\"now\":1800000000,\"aircraft\":[{\"hex\":\"abc001\",\"lon\":0.5,\"lat\":0,"
                      "\"seen_pos\":2,\"track\":270,\"gs\":400}]}",
                      &cfg, &f.sky));
    prepare_frame(&f, 0, 5);
    assert(f.edge_mask && !f.sky.count);
    prepare_frame(&f, 18100, 5);
    assert(!f.edge_mask);
    make_demo(&f.sky, 0, 45);
    demo_edges(&f.sky, 45, false);
    f.mode = DEMO;
    prepare_frame(&f, 0, 5);
    assert((f.edge_mask & (f.edge_mask - 1)) != 0);
    puts("PASS: square and circular crossings, deadline, feed age, tangency and off-screen counts");
}
