#pragma once
// Display-only poses. The original observations drive alerts, history and counts.
#ifndef CALLSIGN_LIMIT
#define CALLSIGN_LIMIT 1
#endif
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

static bool free_slot(const config_t *cfg, int x, int y, int w, int n) {
    if (x < 12 || x+w > 228 || y < 22 || y+12 > 228) return false;
    if (cfg->circle) {
        int dx = abs(x+w/2-120) + (w+1)/2, dy = abs(y+6-120) + 6;
        if (dx*dx + dy*dy > 105*105) return false;
    }
    if (overlaps(x,y,w,114,114,13,13)) return false;
    for (int i = 0; i < n; i++) {
        const pose_t *q = &poses[i];
        if (overlaps(x,y,w,q->x8/8-9,q->y8/8-9,19,19)) return false;
        if (q->width && overlaps(x,y,w,q->tag_x-3,q->tag_y-3,q->width+6,18)) return false;
    }
    const uint8_t *p = cfg->labels;
    if (p) {
        int count = *p++;
        while (count--) {
            if (overlaps(x,y,w,p[0]+7,p[1]+7,p[2]+2,p[3]+2)) return false;
            p += 4 + p[2]*p[3];
        }
    }
    return true;
}

static bool place_tag(const config_t *cfg, const frame_t *f, int i, bool focus) {
    const char *cs = f->sky.planes[i].callsign;
    if (!cs[0]) return false;
    pose_t *p = &poses[i];
    int x = (p->x8+4)/8, y = (p->y8+4)/8;
    int w = line_width(&caption, cs, 1)+4;
    const int xx[] = {x+11,x-w-11,x-w/2,x-w/2,x+11,x-w-11,x+11,x-w-11,x-w+4,x-4,x-w+4,x-4};
    const int yy[] = {y-6,y-6,y-23,y+11,y-21,y-21,y+9,y+9,y-23,y-23,y+11,y+11};
    int slots = focus ? 12 : 8;
    for (int j = -1; j < slots; ++j) {
        int k = j < 0 ? p->side : j;
        if (k < 0 || !free_slot(cfg,xx[k],yy[k],w,f->sky.count)) continue;
        p->side = k;
        p->width = w;
        p->tag_x = xx[k];
        p->tag_y = yy[k];
        return true;
    }
    return false;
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
    int tags = 0;
    if (CALLSIGN_LIMIT && f->focus >= 0 && place_tag(cfg,f,f->focus,true)) tags++;
    for (int i = 0; i < n && tags < CALLSIGN_LIMIT; ++i)
        if (i != f->focus && place_tag(cfg,f,i,false)) tags++;
    pose_count = n;
    last_plot = ms;
    return true;
}

static void draw_tags(const frame_t *f) {
    for (int i = 0; i < f->sky.count; ++i) {
        const pose_t *p = &poses[i];
        int x = p->tag_x, y = p->tag_y;
        if (!p->width || y >= g_strip_y1 || y+12 <= g_strip_y0) continue;
        for (int j = 0; j < 12; ++j)
            for (int k = 0; k < p->width; ++k)
                put_px_alpha(x+k,y+j,5,11,24,175);
        typeset(&caption,x+2,y+2,f->sky.planes[i].callsign,1,
                i == f->focus ? AMBER : RGB(158,196,211));
    }
}
