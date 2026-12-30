#include "flight.h"
#include "cJSON.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>

#define RAD (0.017453292519943295)
#define field cJSON_GetObjectItemCaseSensitive

static double num(const cJSON *o, const char *k) { return cJSON_GetNumberValue(field(o, k)); }

static const char *str(const cJSON *o, const char *k) {
    const char *s = cJSON_GetStringValue(field(o, k));
    return s ? s : "";
}

// Limit recursion before passing untrusted input to cJSON on a small task stack.
static bool shallow(const char *s) {
    int depth = 0;
    bool quoted = false;
    for (; *s; s++) {
        if (quoted && *s == '\\' && s[1]) {
            s++;
            continue;
        }
        if (*s == '"') quoted = !quoted;
        if (quoted) continue;
        if ((*s == '[' || *s == '{') && ++depth > 8) return false;
        if ((*s == ']' || *s == '}') && --depth < 0) return false;
    }
    return !quoted && !depth;
}

bool config_parse(const char *json, config_t *cfg) {
    if (!shallow(json)) return false;
    cJSON *root = cJSON_ParseWithOpts(json, NULL, true);
    if (!root) return false;
    const char *ssid = str(root, "ssid"), *pw = str(root, "password"), *url = str(root, "url");
    double lat = num(root, "lat"), lon = num(root, "lon"), range = num(root, "range");
    double tz = num(root, "utc_minutes"), bright = num(root, "brightness");
    bool saved = cJSON_IsTrue(field(root, "saved_wifi"));
    double olat = num(root, "origin_lat"), olon = num(root, "origin_lon");
    bool origin = field(root, "origin_lat") || field(root, "origin_lon");
    bool ok = (!origin || (fabs(olat) <= 90 && fabs(olon) <= 180)) &&
              (saved || (strlen(ssid) > 0 && strlen(ssid) < sizeof(cfg->ssid) && strlen(pw) >= 8 &&
                         strlen(pw) < sizeof(cfg->password))) &&
              (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0) &&
              strlen(url) > 7 && strlen(url) < sizeof(cfg->url) && !strpbrk(url, "@?# \r\n\t") &&
              fabs(lat) <= 90 && fabs(lon) <= 180 && range >= 10 && range <= 150 && tz >= -720 &&
              tz <= 840 && bright >= 5 && bright <= 100;
    if (ok) {
        memset(cfg, 0, sizeof(*cfg));
        cfg->saved_wifi = saved;
        cfg->relay_origin = origin;
        cfg->origin_lat = origin ? olat : lat;
        cfg->origin_lon = origin ? olon : lon;
        cfg->alert_km = 5;
        if (!saved) {
            strcpy(cfg->ssid, ssid);
            strcpy(cfg->password, pw);
        }
        strcpy(cfg->url, url);
        cfg->lat = lat;
        cfg->lon = lon;
        cfg->range_km = (int)range;
        cfg->utc_minutes = (int)tz;
        cfg->brightness = (int)bright;
    }
    cJSON_Delete(root);
    return ok;
}

static void code(char *dst, size_t n, const char *s) {
    while (*s == ' ')
        s++;
    for (; n > 1 && isalnum((unsigned char)*s); n--)
        *dst++ = toupper((unsigned char)*s++);
    *dst = 0;
}

static void insert_nearest(snapshot_t *out, aircraft_t p) {
    int n = out->count;
    for (int i = 0; i < n; i++)
        if (!strcmp(out->planes[i].key, p.key)) return;
    int pos = n;
    while (pos > 0 && out->planes[pos - 1].dist_km > p.dist_km) {
        if (pos < MAX_AIRCRAFT) out->planes[pos] = out->planes[pos - 1];
        pos--;
    }
    if (pos < MAX_AIRCRAFT) out->planes[pos] = p;
    if (n < MAX_AIRCRAFT) out->count++;
}

static bool inside(const config_t *cfg, double x, double y) {
    if (cfg->circle) return hypot(x, y) <= cfg->range_km;
    return fabs(x) <= cfg->range_km && fabs(y) <= cfg->range_km;
}

// Clip the flight's forward track to the visible square or circle. Times are
// relative to the observation, in seconds. Screen axes are east and south.
static bool clip_axis(double p, double v, double r, double *enter, double *exit) {
    if (fabs(v) < 1e-9) return fabs(p) < r;
    double a = (-r - p) / v, b = (r - p) / v;
    *enter = fmax(*enter, fmin(a, b));
    *exit = fmin(*exit, fmax(a, b));
    return *enter < *exit;
}

static void forecast(snapshot_t *s, const aircraft_t *a, int range, bool circle) {
    if (a->hdg < 0 || a->spd_kmh <= 100) return;
    double x = a->dx_km, y = a->dy_km, r = range;
    double speed = a->spd_kmh / 3600.0;
    double vx = sin(a->hdg * RAD) * speed, vy = -cos(a->hdg * RAD) * speed;
    double enter = -INFINITY, exit = INFINITY;
    if (circle) {
        double cross = (x * vy - y * vx) / speed;
        double chord = r * r - cross * cross;
        if (chord <= 1e-7) return; // Tangency is not a crossing.
        double center = -(x * vx + y * vy) / (speed * speed);
        double half = sqrt(chord) / speed;
        enter = center - half;
        exit = center + half;
    } else if (!clip_axis(x, vx, r, &enter, &exit) || !clip_axis(y, vy, r, &enter, &exit)) {
        return;
    }
    bool inbound = circle ? hypot(x, y) > r : fmax(fabs(x), fabs(y)) > r;
    double t = inbound ? enter : exit;
    if (t <= 0 || t > 200 || exit - enter < 1) return;
    int due = (int)lround(t * 1000) - a->age_ms;
    if (due <= 0) return;
    crossing_t e = {.due_ms = due,
                    .age_ms = a->age_ms,
                    .inbound = inbound,
                    .x = 120 + lround((x + vx * t) * 115 / r),
                    .y = 120 + lround((y + vy * t) * 115 / r)};
    memcpy(e.cs, a->callsign, sizeof(e.cs));
    memcpy(e.key, a->key, sizeof(e.key));
    for (int j = 0; j < s->n_edges; ++j)
        if (!strcmp(s->edges[j].key, e.key)) return;
    int i = s->n_edges;
    while (i && s->edges[i - 1].due_ms > due) {
        if (i < MAX_EDGES) s->edges[i] = s->edges[i - 1];
        --i;
    }
    if (i < MAX_EDGES) s->edges[i] = e;
    if (s->n_edges < MAX_EDGES) ++s->n_edges;
}

static void add_track(snapshot_t *out, const config_t *cfg, aircraft_t p) {
    forecast(out, &p, cfg->range_km, cfg->circle);
    if (inside(cfg, p.dx_km, p.dy_km)) insert_nearest(out, p);
}

// Spherical azimuthal equidistant projection, in km east and south.
static void project(const config_t *cfg, double lat, double lon, double *east, double *south) {
    double a = cfg->lat * RAD, b = lat * RAD, dl = (lon - cfg->lon) * RAD;
    double x = cos(b) * sin(dl), y = cos(a) * sin(b) - sin(a) * cos(b) * cos(dl);
    double z = sin(a) * sin(b) + cos(a) * cos(b) * cos(dl), d = hypot(x, y);
    double factor = d > 0 ? 6371 * atan2(d, z) / d : 0;
    *east = factor * x;
    *south = -factor * y;
}

// Native relay offsets have a fixed station origin.
static void add_relative(snapshot_t *out, const config_t *cfg, const cJSON *a) {
    if (cJSON_GetArraySize(a) < 9) return;
    double x = cJSON_GetNumberValue(cJSON_GetArrayItem(a, 4));
    double y = cJSON_GetNumberValue(cJSON_GetArrayItem(a, 5));
    double ox, oy;
    project(cfg, cfg->origin_lat, cfg->origin_lon, &ox, &oy);
    x += ox;
    y += oy;
    if (!isfinite(x) || !isfinite(y) || fabs(x) > 400 || fabs(y) > 400) return;
    double km = hypot(x, y);
    aircraft_t p = {.dx_km = x, .dy_km = y, .dist_km = km, .hdg = -1, .spd_kmh = -1, .alt_m = NO_ALT};
    const char *key = cJSON_GetStringValue(cJSON_GetArrayItem(a, 0));
    const char *cs = cJSON_GetStringValue(cJSON_GetArrayItem(a, 1));
    const char *route = cJSON_GetStringValue(cJSON_GetArrayItem(a, 2));
    const char *type = cJSON_GetStringValue(cJSON_GetArrayItem(a, 3));
    code(p.key, sizeof(p.key), key ? key : "");
    if (!p.key[0]) return;
    code(p.callsign, sizeof(p.callsign), cs ? cs : "");
    if (!p.callsign[0]) snprintf(p.callsign, sizeof(p.callsign), "%.8s", p.key);
    code(p.type, sizeof(p.type), type ? type : "");
    if (route && strlen(route) == 7 && (route[3] == '-' || route[3] == '>') &&
        strspn(route, "ABCDEFGHIJKLMNOPQRSTUVWXYZ->") == 7) {
        strcpy(p.route, route);
        p.route[3] = '-';
    }
    double hdg = cJSON_GetNumberValue(cJSON_GetArrayItem(a, 6));
    double alt = cJSON_GetNumberValue(cJSON_GetArrayItem(a, 7));
    double speed = cJSON_GetNumberValue(cJSON_GetArrayItem(a, 8));
    if (hdg >= 0 && hdg <= 360) p.hdg = lround(hdg) % 360;
    if (alt >= -610 && alt <= 31000) p.alt_m = lround(alt);
    if (speed >= 0 && speed < 3704) p.spd_kmh = lround(speed);
    add_track(out, cfg, p);
}

static void add_plane(snapshot_t *out, const config_t *cfg, const cJSON *a) {
    double lat = num(a, "lat"), lon = num(a, "lon"), age = num(a, "seen_pos");
    const char *key = str(a, "hex");
    if (*key == '~') key++;
    if (!(fabs(lat) <= 90 && fabs(lon) <= 180 && age >= 0 && age < 20) || strlen(key) != 6 ||
        strspn(key, "abcdefABCDEF0123456789") != 6 || !strcmp(str(a, "alt_baro"), "ground") ||
        !strcmp(str(a, "altitude"), "ground"))
        return;
    double x, y;
    project(cfg, lat, lon, &x, &y);
    if (!isfinite(x) || !isfinite(y) || fabs(x) > 400 || fabs(y) > 400) return;
    aircraft_t p = {.dx_km = x,
                    .dy_km = y,
                    .dist_km = hypot(x, y),
                    .age_ms = (int)(age * 1000),
                    .alt_m = NO_ALT,
                    .hdg = -1,
                    .spd_kmh = -1};
    code(p.key, sizeof(p.key), key);
    code(p.callsign, sizeof(p.callsign), str(a, "flight"));
    if (!p.callsign[0]) snprintf(p.callsign, sizeof(p.callsign), "%.8s", p.key);
    code(p.type, sizeof(p.type), str(a, "t"));
    const char *from = str(a, "from"), *to = str(a, "to");
    if (strlen(from) == 3 && strlen(to) == 3 && strspn(from, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == 3 &&
        strspn(to, "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == 3)
        snprintf(p.route, sizeof(p.route), "%.3s-%.3s", from, to);
    double alt = num(a, "alt_baro"), speed = num(a, "gs"), track = num(a, "track");
    if (isnan(alt)) alt = num(a, "altitude");
    if (isnan(speed)) speed = num(a, "speed");
    if (alt >= -2000 && alt <= 100000) p.alt_m = lround(alt * .3048);
    if (speed >= 0 && speed < 2000) p.spd_kmh = lround(speed * 1.852);
    if (track >= 0 && track <= 360) p.hdg = lround(track) % 360;
    add_track(out, cfg, p);
}

static const char *space(const char *s) {
    while (isspace((unsigned char)*s))
        s++;
    return s;
}

// Parse one aircraft at a time, so heap usage doesn't scale with traffic.
bool parse_feed(const char *json, const config_t *cfg, snapshot_t *out) {
    memset(out, 0, sizeof(*out));
    if (!shallow(json)) return false;
    const char *p = space(json);
    if (*p != '{') return false;
    bool aircraft = false, timestamp = false;
    do {
        p = space(p + 1);
        if (*p != '"') return false;
        cJSON *key = cJSON_ParseWithOpts(p, &p, false);
        if (!key) return false;
        bool relative = !strcmp(key->valuestring, "ac");
        bool list = relative || !strcmp(key->valuestring, "aircraft"),
             now = !strcmp(key->valuestring, "ts") || !strcmp(key->valuestring, "now");
        bool demo = !strcmp(key->valuestring, "simulation");
        cJSON_Delete(key);
        p = space(p);
        if (*p != ':') return false;
        p = space(p + 1);
        if (list) {
            if (aircraft || *p != '[') return false;
            aircraft = true;
            out->relative = relative;
            p = space(p + 1);
            if (*p != ']')
                for (;;) {
                    if (*p != (relative ? '[' : '{')) return false;
                    cJSON *a = cJSON_ParseWithOpts(p, &p, false);
                    if (!a) return false;
                    if (relative)
                        add_relative(out, cfg, a);
                    else
                        add_plane(out, cfg, a);
                    cJSON_Delete(a);
                    p = space(p);
                    if (*p != ',') break;
                    p = space(p + 1);
                }
            if (*p != ']') return false;
            p++;
        } else {
            cJSON *v = cJSON_ParseWithOpts(p, &p, false);
            if (!v) return false;
            if (now) {
                out->epoch = cJSON_GetNumberValue(v);
                timestamp = out->epoch >= 1600000000 && out->epoch < 4102444800.0;
            }
            if (demo) out->simulation = cJSON_IsTrue(v);
            cJSON_Delete(v);
        }
        p = space(p);
    } while (*p == ',');
    return aircraft && timestamp && *p == '}' && !*space(p + 1);
}

void remember_trails(snapshot_t *next, const snapshot_t *prev) {
    if (next->epoch - prev->epoch > (next->relative ? 70 : 20) || next->epoch <= prev->epoch ||
        next->simulation != prev->simulation)
        return;
    for (int i = 0; i < next->count; i++) {
        aircraft_t *a = &next->planes[i];
        for (int j = 0; j < prev->count; j++) {
            const aircraft_t *b = &prev->planes[j];
            if (strcmp(a->key, b->key)) continue;
            float delta = hypotf(a->dx_km - b->dx_km, a->dy_km - b->dy_km);
            if (delta > (next->relative ? 19 : 12)) break;
            int push = delta > .01f;
            int start = (push && b->trail_n == TRAIL_LEN);
            int n = b->trail_n - start;
            memcpy(a->trail_x, b->trail_x + start, n * sizeof(float));
            memcpy(a->trail_y, b->trail_y + start, n * sizeof(float));
            if (push) {
                a->trail_x[n] = b->dx_km;
                a->trail_y[n] = b->dy_km;
            }
            a->trail_n = n + push;
            break;
        }
    }
}

void make_demo(snapshot_t *sky, int64_t ms, int range) {
    static const struct {
        char cs[9], type[5], route[8];
        int angle, speed, alt, offset, start;
    } flights[] = {
        {"CZ7821", "A321", "YIW-CAN", 222, 520, 3040, 2, -17},
        {"MU5176", "C919", "SHA-KMG", 248, 865, 9510, 19, -1},
        {"CA1735", "B738", "HGH-SZX", 185, 802, 8750, 27, -13},
        {"MF8062", "B789", "XMN-PEK", 15, 886, 10400, 19, -21},
        {"ZH9238", "A20N", "SZX-YIW", 68, 538, 4820, 11, -26},
        {"FM9256", "B738", "KWE-SHA", 150, 832, 9800, 10, 25},
        {"CX402", "B77W", "HKG-PVG", 33, 884, 11100, 34, 5},
        {"HO1207", "A320", "PVG-FOC", 166, 750, 7810, -33, 12},
        {"KN5210", "B737", "YIW-PKX", 15, 382, 1890, -8, 12},
    };
    memset(sky, 0, sizeof(*sky));
    sky->simulation = true;
    sky->received_ms = ms;
    for (int i = 0; i < (int)(sizeof(flights) / sizeof(flights[0])); i++) {
        float k = range / 45.f, cross = flights[i].offset * k;
        float limit = sqrtf(range * range - cross * cross);
        float along =
            fmodf(flights[i].start * k + limit + ms / 3600000.f * flights[i].speed, 2 * limit) - limit;
        float u = sinf(flights[i].angle * RAD), v = -cosf(flights[i].angle * RAD);
        aircraft_t *a = &sky->planes[sky->count++];
        strcpy(a->callsign, flights[i].cs);
        strcpy(a->key, flights[i].cs);
        strcpy(a->route, flights[i].route);
        strcpy(a->type, flights[i].type);
        a->hdg = flights[i].angle;
        a->alt_m = flights[i].alt;
        a->spd_kmh = flights[i].speed;
        a->dx_km = u * along - v * cross;
        a->dy_km = v * along + u * cross;
        a->dist_km = hypotf(a->dx_km, a->dy_km);
        for (int j = TRAIL_LEN; j > 0; j--) {
            float back = j * k * .75f;
            if (along - back < -limit) continue;
            a->trail_x[a->trail_n] = a->dx_km - u * back;
            a->trail_y[a->trail_n++] = a->dy_km - v * back;
        }
    }
}

void demo_edges(snapshot_t *s, int range, bool circle) {
    for (int i = 0; i < s->count; i++)
        forecast(s, &s->planes[i], range, circle);
    aircraft_t example = {.key = "IN1",
                          .callsign = "DEMO7",
                          .dx_km = range * 1.13f,
                          .dy_km = range * .35f,
                          .hdg = 270,
                          .spd_kmh = 900};
    forecast(s, &example, range, circle);
}

void prepare_frame(frame_t *f, int64_t now, int alert_km) {
    int expire = f->sky.relative ? 75000 : EXPIRE_MS;
    snapshot_t *s = &f->sky;
    int64_t elapsed = now - s->received_ms;
    if (f->mode == LIVE && elapsed >= expire) f->mode = STALE;
    if (f->mode != DEMO && f->mode != LIVE) s->count = 0;
    f->edge_mask = 0;
    if (f->mode == LIVE || f->mode == DEMO) {
        int shown = 0;
        for (int i = 0; i < s->n_edges && shown < 4; ++i) {
            const crossing_t *e = &s->edges[i];
            int64_t left = e->due_ms - elapsed;
            if (left <= 0 || left > 120000 || elapsed + e->age_ms >= expire) continue;
            bool crowded = false;
            for (int j = 0; j < i; ++j) {
                if (!(f->edge_mask & (1u << j))) continue;
                if (abs((int)e->x - s->edges[j].x) < 56 && abs((int)e->y - s->edges[j].y) < 18)
                    crowded = true;
            }
            if (!crowded) {
                f->edge_mask |= 1u << i;
                ++shown;
            }
        }
    }
    int n = 0, focus = -1;
    float near = alert_km, best = 301;
    f->overhead = false;
    f->eta_seconds = -1;
    for (int i = 0; i < s->count; i++) {
        aircraft_t *a = &s->planes[i];
        if (a->age_ms + elapsed >= expire) continue;
        if (n != i) s->planes[n] = *a;
        if (alert_km && a->dist_km <= near) {
            near = a->dist_km;
            focus = n;
            f->overhead = true;
            f->eta_seconds = -1;
        } else if (alert_km && !f->overhead && a->hdg >= 0 && a->spd_kmh > 100 &&
                   a->age_ms + elapsed < (s->relative ? 35000 : 10000)) {
            float u = sinf(a->hdg * RAD), v = -cosf(a->hdg * RAD);
            float ahead = -(a->dx_km * u + a->dy_km * v);
            float cross = fabsf(a->dx_km * v - a->dy_km * u);
            float sec = ahead * 3600 / a->spd_kmh - (a->age_ms + elapsed) / 1000.f;
            if (cross <= alert_km && sec > 0 && sec < best) {
                best = sec;
                focus = n;
                f->eta_seconds = (int)ceilf(sec);
            }
        }
        n++;
    }
    s->count = n;
    // Track the aircraft, not its distance rank. Refreshes may reorder the list.
    if (!n) {
        f->focus = -1;
        f->focus_key[0] = 0;
        return;
    }
    int current = -1;
    for (int i = 0; i < n; ++i) {
        if (!strcmp(s->planes[i].key, f->focus_key)) {
            current = i;
            break;
        }
    }
    if (focus < 0) {
        if (current < 0)
            focus = 0;
        else if (now - f->focus_since_ms >= FOCUS_INTERVAL_MS && n > 1)
            focus = (current + 1) % n;
        else
            focus = current;
    }
    if (focus != current) {
        memcpy(f->focus_key, s->planes[focus].key, sizeof f->focus_key);
        f->focus_since_ms = now;
    }
    f->focus = focus;
}
