#include "view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_rom_crc.h"
#include "miniz.h"
#else
#include <zlib.h>
#endif

static uint32_t checksum(const uint8_t *data, size_t len) {
#ifdef ESP_PLATFORM
    return esp_rom_crc32_le(0, data, len);
#else
    return (uint32_t)crc32(0, data, len);
#endif
}

// YK02, center in microdegrees, range, flags, alert radius, reserved,
// zlib stream of row-major two-bit pixels, then CRC32 of all preceding bytes.
// Extended square maps append a count and bounded x/y/w/h tiles. Each byte
// holds a 4-bit navy halo in the high nibble and 4-bit ink coverage below.
static bool labels_valid(const uint8_t *p) {
    const uint8_t *end = p + LABEL_BYTES;
    int count = *p++;
    if (count == 0 || count > 12) return false;
    while (count--) {
        if (end - p < 4) return false;
        int x = p[0], y = p[1], w = p[2], h = p[3];
        p += 4;
        if (w < 1 || h < 1 || x + w > 224 || y + h > 224 || end - p < w * h) return false;
        p += w * h;
    }
    return true;
}

bool view_decode(config_t *cfg, const uint8_t *data, size_t len, uint8_t *pixels) {
    if (len < 20 || len > VIEW_MAX || memcmp(data, "YK02", 4)) return false;
    int32_t lat, lon;
    uint32_t sum;
    memcpy(&lat, data + 4, 4);
    memcpy(&lon, data + 8, 4);
    memcpy(&sum, data + len - 4, 4);
    if (sum != checksum(data, len - 4) || lat < -90000000 || lat > 90000000 || lon < -180000000 ||
        lon > 180000000 || data[12] < 10 || data[12] > 150 || data[13] > 7 || data[14] > 30 ||
        data[15] > 1)
        return false;
    bool has_map = data[13] & 4;
    bool labels = data[15] == 1;
    if (labels && (!has_map || (data[13] & 1))) return false;
    const size_t expected_size = labels ? VIEW_BYTES : MAP_BYTES;
    if (has_map) {
        size_t n = len - 20;
#ifdef ESP_PLATFORM
        tinfl_decompressor *d = calloc(1, sizeof(*d));
        if (!d) return false;
        tinfl_init(d);
        size_t out = expected_size;
        tinfl_status status =
            tinfl_decompress(d, data + 16, &n, pixels, pixels, &out,
                             TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        free(d);
        if (status != TINFL_STATUS_DONE || out != expected_size || n != len - 20) return false;
#else
        uLongf out = expected_size;
        if (uncompress(pixels, &out, data + 16, n) != Z_OK || out != expected_size) return false;
#endif
    } else if (len != 20)
        return false;
    if (labels && !labels_valid(pixels + MAP_BYTES)) return false;
    cfg->labels = labels ? pixels + MAP_BYTES : NULL;
    cfg->lat = lat / 1e6;
    cfg->lon = lon / 1e6;
    cfg->range_km = data[12];
    cfg->circle = data[13] & 1;
    cfg->hide_trail = data[13] & 2;
    cfg->alert_km = data[14];
    cfg->map = has_map ? pixels : NULL;
    return true;
}

#ifdef ESP_PLATFORM
static uint8_t pixels[VIEW_BYTES], packet[VIEW_MAX];
static size_t used, expected;
uint32_t view_load(nvs_handle_t store, config_t *cfg) {
    size_t len = sizeof(packet);
    if (nvs_get_blob(store, "view", packet, &len) != ESP_OK || !view_decode(cfg, packet, len, pixels))
        return 0;
    return checksum(packet, len - 4);
}

static int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// Acknowledge every block. Only a verified COMMIT is allowed to change NVS.
bool view_receive(nvs_handle_t store, const char *cmd, char *reply, size_t size) {
    snprintf(reply, size, "ERR packet");
    if (!strncmp(cmd, "BEGIN ", 6)) {
        used = 0;
        expected = 0;
        char *end;
        unsigned long len = strtoul(cmd + 6, &end, 10);
        if (*end || len < 20 || len > sizeof(packet)) return false;
        expected = len;
    } else if (expected && !strncmp(cmd, "HEX ", 4)) {
        const char *p = cmd + 4;
        size_t n = strlen(p);
        if (!n || n % 2 || n / 2 > expected - used) return false;
        for (size_t i = 0; i < n; i += 2) {
            int a = digit(p[i]), b = digit(p[i + 1]);
            if (a < 0 || b < 0) {
                expected = 0;
                return false;
            }
            packet[used++] = (a << 4) | b;
        }
    } else if (expected && used == expected && !strcmp(cmd, "COMMIT")) {
        expected = 0;
        uint8_t *tmp = malloc(VIEW_BYTES);
        if (!tmp) {
            snprintf(reply, size, "ERR memory");
            return false;
        }
        config_t test = {0};
        bool valid = view_decode(&test, packet, used, tmp);
        free(tmp);
        if (!valid) {
            snprintf(reply, size, "ERR crc-or-map");
            return false;
        }
        uint32_t crc = checksum(packet, used - 4);
        size_t len = sizeof(packet);
        if (nvs_set_blob(store, "view", packet, used) != ESP_OK || nvs_commit(store) != ESP_OK ||
            nvs_get_blob(store, "view", packet, &len) != ESP_OK || len != used ||
            checksum(packet, len - 4) != crc) {
            snprintf(reply, size, "ERR storage");
            return false;
        }
        snprintf(reply, size, "SAVED %08lx", (unsigned long)crc);
        return true;
    } else
        return false;
    snprintf(reply, size, "ACK %u", (unsigned)used);
    return false;
}
#endif
