#include "view.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>
static uint8_t raw[VIEW_BYTES], packet[VIEW_MAX] = "YK02", pixels[VIEW_BYTES];
static config_t cfg;
static bool verify(size_t n) {
    uLongf len = VIEW_MAX - 20;
    assert(compress(packet + 16, &len, raw, n) == Z_OK);
    uint32_t crc = crc32(0, packet, len + 16);
    memcpy(packet + 16 + len, &crc, 4);
    return view_decode(&cfg, packet, len + 20, pixels);
}
int main(void) {
    packet[12] = 45;
    packet[13] = 4;
    packet[15] = 1;
    uint8_t *l = raw + MAP_BYTES;
    assert(!verify(VIEW_BYTES));
    l[0] = 1;
    l[1] = 223;
    l[2] = 223;
    l[3] = 1;
    l[4] = 1;
    l[5] = 255;
    assert(verify(VIEW_BYTES) && cfg.labels && cfg.labels[5] == 255);
    assert(!verify(VIEW_BYTES - 1));
    l[3] = 2;
    assert(!verify(VIEW_BYTES));
    l[1] = 1;
    l[2] = 1;
    l[3] = 128;
    l[4] = 40;
    assert(!verify(VIEW_BYTES));
    l[3] = 2;
    l[4] = 2;
    l[0] = 13;
    assert(!verify(VIEW_BYTES));
    l[0] = 1;
    packet[13] = 5;
    assert(!verify(VIEW_BYTES));
    packet[15] = 0;
    assert(verify(MAP_BYTES) && !cfg.labels);
    puts("PASS: label bounds, lengths, square mode, legacy map");
}
