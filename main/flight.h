#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define MAX_AIRCRAFT 24
#define FOCUS_INTERVAL_MS 30000
#define TRAIL_LEN 12
#define MAX_FEED (48 * 1024)
#define NO_ALT (-9999)
#define EXPIRE_MS 20000
#define MAP_BYTES (224 * 224 / 4)

typedef struct {
    char ssid[33], password[64], url[161];
    double lat, lon;
    int range_km, utc_minutes, brightness;
    int alert_km;
    bool circle, hide_trail, saved_wifi, relay_origin;
    double origin_lat, origin_lon;
    const uint8_t *map;
    const uint8_t *labels;
} config_t;

typedef struct {
    char key[13], callsign[9], type[5], route[8];
    float dx_km, dy_km, dist_km; // east and south
    int hdg, alt_m, spd_kmh, age_ms;
    float trail_x[TRAIL_LEN], trail_y[TRAIL_LEN];
    int trail_n;
} aircraft_t;

#define MAX_EDGES 24
typedef struct {
    char key[13], cs[9];
    int due_ms, age_ms;
    uint8_t x, y;
    bool inbound;
} crossing_t;

typedef struct {
    crossing_t edges[MAX_EDGES];
    int n_edges;
    aircraft_t planes[MAX_AIRCRAFT];
    bool relative;
    int count;
    double epoch;
    int64_t received_ms;
    bool simulation;
} snapshot_t;

typedef enum {
    DEMO,
    CONNECTING,
    WAITING,
    LIVE,
    STALE,
    BAD_FEED,
    TOO_LARGE,
    STORAGE_ERROR
} mode_t_radar;
typedef struct {
    snapshot_t sky;
    mode_t_radar mode;
    int focus, eta_seconds;
    uint32_t edge_mask;
    bool overhead;
    // Display-owned state, retained when the network replaces the snapshot.
    char focus_key[13];
    int64_t focus_since_ms;
} frame_t;

bool config_parse(const char *json, config_t *cfg);
bool parse_feed(const char *json, const config_t *cfg, snapshot_t *out);
void remember_trails(snapshot_t *next, const snapshot_t *prev);
void make_demo(snapshot_t *sky, int64_t ms, int range);
void demo_edges(snapshot_t *sky, int range, bool circle);
void prepare_frame(frame_t *f, int64_t now, int alert_km);
void display_frame(const frame_t *frame, const config_t *cfg, int64_t ms);
void display_init(int brightness);
