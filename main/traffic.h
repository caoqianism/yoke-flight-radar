#pragma once
// Display-only poses. The original observations drive alerts, history and counts.
typedef struct {
    char key[13];
    int x8, y8, tag_x, tag_y, width, side;
    float vx, vy, ex, ey;
    int64_t epoch_ms, correction_start;
} pose_t;
static pose_t traffic[2][MAX_AIRCRAFT];
static pose_t *poses = traffic[0], *prior = traffic[1];
static int pose_count;
static int64_t last_plot = -1;

static int clamp8(float x) {
    return (int)lroundf(fminf(224, fmaxf(15, x)) * 8);
}
static void predict(pose_t *p, const pose_t *old, const aircraft_t *a, int64_t now,
                    const frame_t *f, const config_t *cfg) {
    memcpy(p->key, a->key, sizeof p->key);
    p->side = old ? old->side : -1;
    p->epoch_ms = f->sky.received_ms - a->age_ms;
    bool moving = f->mode == LIVE && a->hdg >= 0 && a->spd_kmh > 0;
    bool fresh = !old || old->epoch_ms != p->epoch_ms;
    if (moving && !fresh) {
        p->vx = old->vx;
        p->vy = old->vy;
        p->ex = old->ex;
        p->ey = old->ey;
        p->correction_start = old->correction_start;
    } else if (moving) {
        float angle = a->hdg * .01745329252f;
        p->vx = sinf(angle) * a->spd_kmh / 3600000.f;
        p->vy = -cosf(angle) * a->spd_kmh / 3600000.f;
    }
    int64_t age = now - p->epoch_ms;
    int limit = f->sky.relative ? 35000 : 10000;
    float dt = age < 0 ? 0 : age > limit ? limit : age;
    float x = a->dx_km + dt * p->vx, y = a->dy_km + dt * p->vy;
    float scale = (float)SCOPE_RAD / cfg->range_km;
    // Stop at the visible boundary pending a new observation.
    float extent = cfg->circle ? sqrtf(x*x+y*y) : fmaxf(fabsf(x), fabsf(y));
    if (extent > cfg->range_km) {
        x *= cfg->range_km / extent;
        y *= cfg->range_km / extent;
    }
    x = SCOPE_CX + x * scale;
    y = SCOPE_CY + y * scale;
    if (moving && fresh && old && age >= 0 && age < limit &&
        p->epoch_ms > old->epoch_ms && now - last_plot < 1000) {
        float ex = old->x8 * .125f - x, ey = old->y8 * .125f - y;
        // Ease small corrections only. Never connect a lost/reacquired track.
        if (ex*ex + ey*ey <= 64) {
            p->ex = ex;
            p->ey = ey;
            p->correction_start = now;
        }
    }
    float k = fmaxf(0, 1 - (now - p->correction_start) / 6000.f);
    p->x8 = clamp8(x + k * p->ex);
    p->y8 = clamp8(y + k * p->ey);
}

static bool overlaps(int x, int y, int w, int u, int v, int a, int b) {
    return x < u+a && x+w > u && y < v+b && y+12 > v;
}

// Towns are background. Keep the selected callsign visible even in a cluster.
static int tag_cost(const config_t *cfg, int x, int y, int w, int n) {
    int cost = overlaps(x,y,w,114,114,13,13) ? 1 : 0;
    if (cfg->circle) {
        int dx = abs(x+w/2-120) + (w+1)/2, dy = abs(y+6-120) + 6;
        if (dx*dx + dy*dy > 105*105) cost += 2*n+2;
    }
    for (int i = 0; i < n; i++) {
        const pose_t *q = &poses[i];
        if (overlaps(x,y,w,q->x8/8-9,q->y8/8-9,19,19)) cost += 2;
    }
    return cost;
}

// Prefer the previous side when scores tie, so the tag stays steady in motion.
static void place_tag(const config_t *cfg, const frame_t *f) {
    if (f->focus < 0 || f->focus >= f->sky.count) return;
    const char *cs = f->sky.planes[f->focus].callsign;
    if (!cs[0]) return;
    pose_t *p = &poses[f->focus];
    int x = (p->x8+4)/8, y = (p->y8+4)/8;
    int w = line_width(&caption, cs, 1)+4;
    int best = -1;
    for (int j = -1; j < 64; ++j) {
        int k = j < 0 ? p->side : j;
        if (k < 0) continue;
        int side = k % 4, shift = (k/4 + 1)/2;
        if ((k/4) & 1) shift = -shift;
        int tx = side < 2 ? (side == 0 ? x+11 : x-w-11) : x-w/2+shift*3;
        int ty = side < 2 ? y-6+shift : (side == 2 ? y-23 : y+11);
        // At the top and bottom corners slide the horizontal label inwards.
        // With at most eight characters at least one horizontal side always fits.
        if (side < 2) ty = ty < 22 ? 22 : ty > 216 ? 216 : ty;
        if (tx < 12 || tx+w > 228 || ty < 22 || ty > 216) continue;
        int cost = tag_cost(cfg,tx,ty,w,f->sky.count);
        if (best >= 0 && cost >= best) continue;
        best = cost;
        p->side = k;
        p->width = w;
        p->tag_x = tx;
        p->tag_y = ty;
        if (!cost) return;
    }
}

static bool update_poses(const frame_t *f, const config_t *cfg, int64_t ms, bool full) {
    if (!full && ms >= last_plot && ms - last_plot < 200) return false;
    pose_t *tmp = poses;
    poses = prior;
    prior = tmp;
    const int n = f->sky.count;
    for (int i = 0; i < n; ++i) {
        const aircraft_t *a = &f->sky.planes[i];
        const pose_t *old = NULL;
        for (int j = 0; j < pose_count; ++j)
            if (!strcmp(prior[j].key,a->key)) { old = &prior[j]; break; }
        poses[i] = (pose_t){0};
        predict(&poses[i],old,a,ms,f,cfg);
    }
    place_tag(cfg,f);
    pose_count = n;
    last_plot = ms;
    return true;
}

static void draw_tags(const frame_t *f) {
    if (f->focus < 0 || f->focus >= f->sky.count) return;
    const pose_t *p = &poses[f->focus];
    int x = p->tag_x, y = p->tag_y;
    if (!p->width || y >= g_strip_y1 || y+12 <= g_strip_y0) return;
    for (int j = 0; j < 12; ++j)
        for (int k = 0; k < p->width; ++k)
            put_px_alpha(x+k,y+j,5,11,24,224);
    typeset(&caption,x+2,y+2,f->sky.planes[f->focus].callsign,1,AMBER);
}
