#include "flight.h"
#include "font5x7.h"
#include <stdio.h>
#include <math.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_heap_caps.h"
#endif

// ---- Verified ChipYoke c3mini Hardware Pins ----
#define PIN_SCLK 4
#define PIN_MOSI 6
#define PIN_CS 7
#define PIN_DC 3
#define PIN_RST 2
#define PIN_BL 21

#define LCD_W 320
#define LCD_H 240
#define STRIP_H 24

// ---- Radar geometry ----
#define SCOPE_X0 8
#define SCOPE_Y0 8
#define SCOPE_X1 231
#define SCOPE_Y1 231
#define SCOPE_CX 120
#define SCOPE_CY 120
#define SCOPE_RAD 107
static inline uint16_t rgb565_be(uint8_t r, uint8_t g, uint8_t b) {
    uint16_t c = ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
    return (uint16_t)((c >> 8) | (c << 8));
}

static inline uint16_t blend_be(uint16_t bg_be, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint16_t bg = (uint16_t)((bg_be >> 8) | (bg_be << 8));
    uint8_t br = (uint8_t)((bg >> 8) & 0xF8);
    uint8_t bg_g = (uint8_t)((bg >> 3) & 0xFC);
    uint8_t bb = (uint8_t)((bg << 3) & 0xF8);
    uint16_t ia = 255 - a;
    uint8_t or_ = (uint8_t)((br * ia + r * a) >> 8);
    uint8_t og_ = (uint8_t)((bg_g * ia + g * a) >> 8);
    uint8_t ob_ = (uint8_t)((bb * ia + b * a) >> 8);
    return rgb565_be(or_, og_, ob_);
}

static uint16_t *g_strip_bufs[2] = {NULL, NULL};
static uint16_t *g_strip_buf = NULL;
#ifdef ESP_PLATFORM
static esp_lcd_panel_handle_t g_panel = NULL;
static SemaphoreHandle_t g_dma_done_sem = NULL;

static bool IRAM_ATTR on_lcd_trans_done(esp_lcd_panel_io_handle_t panel_io,
                                        esp_lcd_panel_io_event_data_t *edata, void *user_ctx) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(g_dma_done_sem, &woken);
    return woken == pdTRUE;
}

static void set_backlight(int pct) {
    if (pct < 5) pct = 5;
    if (pct > 100) pct = 100;
    uint32_t duty = (uint32_t)((pct * 1023) / 100);
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
}

static void panel_init(void) {
    ledc_timer_config_t lt = {.speed_mode = LEDC_LOW_SPEED_MODE,
                              .duty_resolution = LEDC_TIMER_10_BIT,
                              .timer_num = LEDC_TIMER_0,
                              .freq_hz = 5000,
                              .clk_cfg = LEDC_AUTO_CLK};
    ESP_ERROR_CHECK(ledc_timer_config(&lt));
    ledc_channel_config_t lc = {.gpio_num = PIN_BL,
                                .speed_mode = LEDC_LOW_SPEED_MODE,
                                .channel = LEDC_CHANNEL_0,
                                .timer_sel = LEDC_TIMER_0,
                                .duty = 820,
                                .hpoint = 0};
    ESP_ERROR_CHECK(ledc_channel_config(&lc));

    spi_bus_config_t bus = {.sclk_io_num = PIN_SCLK,
                            .mosi_io_num = PIN_MOSI,
                            .miso_io_num = -1,
                            .quadwp_io_num = -1,
                            .quadhd_io_num = -1,
                            .max_transfer_sz = LCD_W * STRIP_H * 2 + 64};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));

    g_dma_done_sem = xSemaphoreCreateBinary();
    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_spi_config_t io_cfg = {.dc_gpio_num = PIN_DC,
                                            .cs_gpio_num = PIN_CS,
                                            .pclk_hz = 40 * 1000 * 1000,
                                            .lcd_cmd_bits = 8,
                                            .lcd_param_bits = 8,
                                            .spi_mode = 0,
                                            .trans_queue_depth = 2,
                                            .on_color_trans_done = on_lcd_trans_done};
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &io));

    esp_lcd_panel_dev_config_t dev_cfg = {
        .reset_gpio_num = PIN_RST, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB, .bits_per_pixel = 16};
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &dev_cfg, &g_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(g_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(g_panel));

    static const uint8_t vendor_init[11][16] = {
        {0xB2, 5, 0x0C, 0x0C, 0x00, 0x33, 0x33},
        {0xB7, 1, 0x55},
        {0xBB, 1, 0x1A},
        {0xC0, 1, 0x2C},
        {0xC2, 1, 0x01},
        {0xC3, 1, 0x19},
        {0xC6, 1, 0x0F},
        {0xD0, 2, 0xA4, 0xA1},
        {0xD6, 1, 0xA1},
        {0xE0, 14, 0xF0, 0x03, 0x09, 0x0B, 0x0A, 0x16, 0x2B, 0x33, 0x41, 0x38, 0x14, 0x14, 0x29, 0x2F},
        {0xE1, 14, 0xF0, 0x04, 0x06, 0x09, 0x08, 0x04, 0x2B, 0x32, 0x41, 0x36, 0x12, 0x12, 0x2A, 0x30},
    };
    for (int i = 0; i < 11; i++) {
        ESP_ERROR_CHECK(
            esp_lcd_panel_io_tx_param(io, vendor_init[i][0], vendor_init[i] + 2, vendor_init[i][1]));
    }

    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(g_panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(g_panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(g_panel, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(g_panel, 0, 0));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(g_panel, true));

    g_strip_bufs[0] = heap_caps_malloc(LCD_W * STRIP_H * sizeof(uint16_t), MALLOC_CAP_DMA);
    g_strip_bufs[1] = heap_caps_malloc(LCD_W * STRIP_H * sizeof(uint16_t), MALLOC_CAP_DMA);
    g_strip_buf = g_strip_bufs[0];
}
#else
static uint16_t buffer[LCD_W * STRIP_H];
#endif

void display_init(int brightness) {
#ifdef ESP_PLATFORM
    panel_init();
    ESP_ERROR_CHECK(g_dma_done_sem && g_strip_bufs[0] && g_strip_bufs[1] ? ESP_OK : ESP_ERR_NO_MEM);
    set_backlight(brightness);
#else
    (void)brightness;
    g_strip_bufs[0] = g_strip_bufs[1] = buffer;
#endif
}

// ---- Strip-Aware Drawing Primitives ----
static int g_strip_y0 = 0;
static int g_strip_y1 = STRIP_H;

static inline void put_px(int x, int y, uint16_t c) {
    if (x < 0 || x >= LCD_W || y < g_strip_y0 || y >= g_strip_y1) return;
    g_strip_buf[(y - g_strip_y0) * LCD_W + x] = c;
}

static void fill_rect(int x, int y, int w, int h, uint16_t c) {
    int y0 = y < g_strip_y0 ? g_strip_y0 : y;
    int y1 = (y + h) > g_strip_y1 ? g_strip_y1 : (y + h);
    if (y0 >= y1) return;
    int x0 = x < 0 ? 0 : x;
    int x1 = (x + w) > LCD_W ? LCD_W : (x + w);
    if (x0 >= x1) return;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *row = &g_strip_buf[(yy - g_strip_y0) * LCD_W + x0];
        for (int xx = 0; xx < (x1 - x0); xx++)
            row[xx] = c;
    }
}

static void draw_rect(int x, int y, int w, int h, uint16_t c) {
    fill_rect(x, y, w, 1, c);
    fill_rect(x, y + h - 1, w, 1, c);
    fill_rect(x, y, 1, h, c);
    fill_rect(x + w - 1, y, 1, h, c);
}

static void draw_line(int x0, int y0, int x1, int y1, uint16_t c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_px(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static inline void put_px_alpha(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (x < SCOPE_X0 || x > SCOPE_X1 || y < SCOPE_Y0 || y > SCOPE_Y1) return;
    if (y < g_strip_y0 || y >= g_strip_y1) return;
    uint16_t *p = &g_strip_buf[(y - g_strip_y0) * LCD_W + x];
    *p = blend_be(*p, r, g, b, a);
}

static void draw_line_alpha(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b,
                            uint8_t a) {
    int min_y = y0 < y1 ? y0 : y1;
    int max_y = y0 > y1 ? y0 : y1;
    if (max_y < g_strip_y0 || min_y >= g_strip_y1) return;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_px_alpha(x0, y0, r, g, b, a);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void draw_circle_alpha(int cx, int cy, int rad, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (rad <= 0 || cy + rad < g_strip_y0 || cy - rad >= g_strip_y1) return;
    int x = rad, y = 0, err = 1 - x;
    while (x >= y) {
        put_px_alpha(cx + x, cy + y, r, g, b, a);
        put_px_alpha(cx + y, cy + x, r, g, b, a);
        put_px_alpha(cx - y, cy + x, r, g, b, a);
        put_px_alpha(cx - x, cy + y, r, g, b, a);
        put_px_alpha(cx - x, cy - y, r, g, b, a);
        put_px_alpha(cx - y, cy - x, r, g, b, a);
        put_px_alpha(cx + y, cy - x, r, g, b, a);
        put_px_alpha(cx + x, cy - y, r, g, b, a);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x + 1);
        }
    }
}

static void draw_fading_trail(const aircraft_t *a, float range_km, uint8_t r, uint8_t g, uint8_t b,
                              uint8_t min_a, uint8_t max_a) {
    if (a->trail_n <= 0) return;
    int total = a->trail_n + 1;
    int px[TRAIL_LEN + 1], py[TRAIL_LEN + 1];
    float scale = (float)SCOPE_RAD / range_km;
    for (int i = 0; i < a->trail_n; i++) {
        px[i] = SCOPE_CX + (int)(a->trail_x[i] * scale);
        py[i] = SCOPE_CY + (int)(a->trail_y[i] * scale);
    }
    px[a->trail_n] = SCOPE_CX + (int)(a->dx_km * scale);
    py[a->trail_n] = SCOPE_CY + (int)(a->dy_km * scale);

    int segs = total - 1;
    for (int i = 0; i < segs; i++) {
        uint8_t alpha =
            (uint8_t)(min_a + ((uint32_t)(max_a - min_a) * (uint32_t)(i + 1)) / (uint32_t)segs);
        draw_line_alpha(px[i], py[i], px[i + 1], py[i + 1], r, g, b, alpha);
    }
}
static void draw_char(int x, int y, char ch, uint16_t c, int scale) {
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch < 32 || ch > 95) ch = '?';
    if (y + 7 * scale <= g_strip_y0 || y >= g_strip_y1) return;
    const uint8_t *glyph = FONT5X7[ch - 32];
    for (int col = 0; col < 5; col++) {
        uint8_t bits = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (bits & (1 << row)) {
                if (scale == 1)
                    put_px(x + col, y + row, c);
                else
                    fill_rect(x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }
}

static void draw_str(int x, int y, const char *s, uint16_t c, int scale) {
    if (y + 7 * scale <= g_strip_y0 || y >= g_strip_y1) return;
    int adv = 6 * scale;
    while (*s) {
        draw_char(x, y, *s++, c, scale);
        x += adv;
    }
}
#include "airframes.h"

// Eighth-pixel coverage prevents one-pixel jumps at typical desktop ranges.
static void aircraft_symbol(int x8, int y8, int hdg, bool focus, uint16_t color) {
    int n = focus ? 15 : 11, r = n / 2, x = x8 / 8, y = y8 / 8;
    if (y + r + 1 < g_strip_y0 || y - r >= g_strip_y1) return;
    int id = ((hdg + 2) / 5) % 72;
    const uint8_t *mask = focus ? jet15[id % 18] : jet11[id % 18];
    int fx = x8 & 7, fy = y8 & 7;
    uint16_t weights[16][16] = {0};
    for (int i = 0; i < n * n; ++i) {
        int a = (mask[i >> 1] >> ((i & 1) ? 0 : 4)) & 15;
        if (!a) continue;
        int u = i % n, v = i / n;
        for (int j = id / 18; j; --j) {
            int old = u;
            u = n - 1 - v;
            v = old;
        }
        weights[v][u] += a * (8-fx) * (8-fy);
        weights[v][u+1] += a * fx * (8-fy);
        weights[v+1][u] += a * (8-fx) * fy;
        weights[v+1][u+1] += a * fx * fy;
    }
    uint16_t c = (color >> 8) | (color << 8);
    for (int v = 0; v <= n; ++v)
        for (int u = 0; u <= n; ++u)
            if (weights[v][u])
                put_px_alpha(x+u-r, y+v-r, c >> 8, (c >> 3) & 252, (c << 3) & 248,
                             (weights[v][u]*17 + 32) >> 6);
}

static const char *deg_to_dir(int deg) {
    static const char *DIRS[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return DIRS[((deg + 22) / 45) & 7];
}

#define RGB rgb565_be
#define INK RGB(5, 11, 21)
#define ICE RGB(211, 255, 242)
#define MINT RGB(92, 249, 193)
#define AMBER RGB(255, 194, 71)
#define DIM RGB(133, 166, 196)
#define RULE RGB(37, 60, 82)
#define TEXT(x, y, s, c) draw_str(x, y, s, c, 1)

#include "panel_font.h"

#define PANEL_BG RGB(10, 21, 35)
#define PAPER RGB(228, 242, 250)
#define MUTED RGB(149, 177, 198)
enum { LEFT = 248, RIGHT = 313, ETA_Y = 98 };

static const panel_glyph_t *glyph(const panel_face_t *face, unsigned char ch) {
    int index = ch >= 32 && ch < 128 ? ch - 32 : 0;
    if (!face->glyphs[index].width) index = '-' - 32;
    return &face->glyphs[index];
}

static int line_width(const panel_face_t *face, const char *str, int gap) {
    int width = 0;
    for (; *str; ++str) width += glyph(face, *str)->width + (width ? gap : 0);
    return width;
}

// y is the top of the capitals. Each glyph includes one extra row on either side.
static void typeset(const panel_face_t *face, int x, int y, const char *str, int gap, uint16_t ink) {
    --y;
    if (y >= g_strip_y1 || y + face->height <= g_strip_y0) return;
    uint16_t c = (ink >> 8) | (ink << 8);
    int first = g_strip_y0 > y ? g_strip_y0 - y : 0;
    int end = y + face->height > g_strip_y1 ? g_strip_y1 - y : face->height;
    for (; *str; ++str) {
        const panel_glyph_t *g = glyph(face, *str);
        const uint8_t *pixels = face->alpha + g->start;
        for (int j = first; j < end; ++j) {
            for (int i = 0; i < g->width; ++i) {
                int k = j * g->width + i;
                int v = pixels[k / 2];
                int a = k & 1 ? v & 15 : v >> 4;
                if (a && x + i >= 0 && x + i < LCD_W) {
                    const uint16_t bg = g_strip_buf[(y + j - g_strip_y0)*LCD_W + x+i];
                    put_px(x + i, y + j, blend_be(bg, c >> 8, (c >> 3) & 252,
                                                  (c << 3) & 248, a * 17));
                }
            }
        }
        x += g->width + gap;
    }
}

#include "traffic.h"

// Render above the sweep and range grid but behind flight symbols and readouts.
static void draw_place_names(const uint8_t *p, const snapshot_t *s, float scale) {
    if (!p) return;
    int count = *p++;
    while (count--) {
        int x0 = SCOPE_X0 + p[0], y0 = SCOPE_Y0 + p[1], w = p[2], h = p[3];
        p += 4;
        int intensity = 16;
        if (y0 + h > g_strip_y0 && y0 < g_strip_y1) {
            for (int j = 0; j < s->count; j++) {
                const aircraft_t *a = &s->planes[j];
                float x = SCOPE_CX + a->dx_km * scale, y = SCOPE_CY + a->dy_km * scale;
                if (x > x0 - 4 && x < x0 + w + 4 && y > y0 - 2 && y < y0 + h + 2) {
                    intensity = 6;
                    break;
                }
            }
        }
        int y1 = y0 + h < g_strip_y1 ? y0 + h : g_strip_y1;
        for (int y = y0 < g_strip_y0 ? g_strip_y0 : y0; y < y1; ++y) {
            const uint8_t *src = p + (y - y0) * w;
            uint16_t *dst = g_strip_buf + (y - g_strip_y0) * LCD_W + x0;
            for (int i = 0; i < w; ++i) {
                unsigned a = src[i];
                if (!a) continue;
                uint16_t bg = dst[i];
                if (a >> 4) bg = blend_be(bg, 8, 14, 34, (a >> 4) * 16);
                if (a & 15) bg = blend_be(bg, 174, 200, 222, (a & 15) * intensity);
                dst[i] = bg;
            }
        }
        p += w * h;
    }
}

// Keep forecasts in the eight-pixel margin, separate from measured aircraft.
static void edge_planes(const frame_t *f) {
    for (int k = 0; k < f->sky.n_edges; ++k) {
        if (!(f->edge_mask & (1u << k))) continue;
        const crossing_t *e = &f->sky.edges[k];
        int x = e->x, y = e->y;
        if (y + 4 < g_strip_y0 || y - 4 >= g_strip_y1) continue;
        bool side = abs(x - 120) > abs(y - 120);
        int dir = ((side ? x : y) < 120 ? -1 : 1) * (e->inbound ? -1 : 1);
        uint16_t col = e->inbound ? MINT : RGB(255, 145, 87);
        for (int i = -3; i <= 3; i++) {
            int along = dir * (1 - abs(i));
            put_px(x + (side ? along : i), y + (side ? i : along), col);
            if (abs(i) < 3) put_px(x + (side ? along - dir : i), y + (side ? i : along - dir), col);
        }
    }
}

static void scope(const frame_t *f, const config_t *cfg, int64_t ms, int u, int v) {
    const snapshot_t *s = &f->sky;
    const int cx = SCOPE_CX, cy = SCOPE_CY, r = 107, range = cfg->range_km;
    const bool square = !cfg->circle;
    const float scale = (float)r / range;
    // One byte holds four map pixels. Expand its palette once per boot.
    static uint16_t lut[256][4];
    if (!lut[0][0]) {
        const uint16_t palette[] = {RGB(9, 14, 34), RGB(38, 75, 97), RGB(69, 82, 125),
                                    RGB(152, 175, 204)};
        for (int i = 0; i < 256; i++)
            for (int j = 0; j < 4; j++)
                lut[i][j] = palette[(i >> (2 * j)) & 3];
    }
    for (int y = g_strip_y0; y < g_strip_y1; y++) {
        int dy = y - cy;
        if (y < 8 || y > 231 || (!square && abs(dy) > r)) continue;
        int w = square ? 112 : (int)sqrtf(r * r - dy * dy), last = square ? 111 : w;
        uint16_t *row = &g_strip_buf[(y - g_strip_y0) * LCD_W + cx];
        if (cfg->map) {
            const uint8_t *src = cfg->map + (y - 8) * 56;
            for (int i = 0; i < 56; i++)
                memcpy(row - 112 + 4 * i, lut[src[i]], 8);
            if (!square) {
                for (int x = -112; x < -w; x++)
                    row[x] = INK;
                for (int x = w + 1; x <= 111; x++)
                    row[x] = INK;
            }
            if (!dy) {
                for (int x = -w; x <= last; x++)
                    if (row[x] == lut[0][0]) row[x] = RGB(18, 36, 52);
            } else if (row[0] == lut[0][0])
                row[0] = RGB(18, 36, 52);
        } else {
            for (int dx = -w; dx <= last; dx++) {
                int shade = 25 - (dx * dx + dy * dy) / 1060;
                int grid = (dx % 27 == 0 || dy % 27 == 0) ? 13 : 0;
                if (!dx || !dy) grid = 29;
                row[dx] = RGB(4, shade + 15 + grid, shade + 17 + grid);
            }
        }
        int dot = -w * u + dy * v, cross = -w * v - dy * u;
        for (int dx = -w; dx <= last; dx++, dot += u, cross += v) {
            if (dot <= 0 || cross <= -6144 || (cross >= dot && cross >= 6144)) continue;
            if (cross > 0 && cross < dot) {
                int a = 78 - 78 * cross / dot;
                row[dx] = blend_be(row[dx], f->overhead ? 255 : 66, 255, 172, a * a / 78);
            }
            // Projected distance in Q12 gives a smooth subpixel profile even at shallow angles.
            int d = abs(cross);
            if (d < 6144) {
                int a = (6144 - d) >> 4;
                if (a > 245) a = 245;
                row[dx] = blend_be(row[dx], f->overhead ? 255 : 95, f->overhead ? 193 : 255,
                                   f->overhead ? 55 : 202, a);
            }
        }
    }
    if (square) {
        draw_rect(8, 8, 224, 224, RGB(35, 54, 78));
        for (int i = -1; i <= 1; i += 2) {
            int x = i < 0 ? 8 : 231;
            for (int j = -1; j <= 1; j += 2) {
                int y = j < 0 ? 8 : 231;
                draw_line(x, y, x - 7 * i, y, RGB(74, 108, 132));
                draw_line(x, y, x, y - 7 * j, RGB(74, 108, 132));
            }
        }
        for (int d = -54; d <= 54; d += 54) {
            fill_rect(cx + d, 8, 1, 3, RGB(73, 105, 128));
            fill_rect(cx + d, 229, 1, 3, RGB(73, 105, 128));
            fill_rect(8, cy + d, 3, 1, RGB(73, 105, 128));
            fill_rect(229, cy + d, 3, 1, RGB(73, 105, 128));
        }
    } else {
        draw_circle_alpha(cx, cy, 107, 79, 150, 166, 135);
        draw_circle_alpha(cx, cy, 54, 79, 150, 166, 48);
    }
    draw_place_names(cfg->labels, s, scale);
    if (f->overhead)
        draw_circle_alpha(cx, cy, 5 + (ms % 1600) / 50, 255, 181, 64, 235 - (ms % 1600) / 7);
    fill_rect(cx - 1, cy - 1, 3, 3, ICE);
    fill_rect(115, 9, 11, 10, INK);
    TEXT(118, 10, "N", DIM);
    char buf[24];
    snprintf(buf, sizeof(buf), "%dKM", range);
    fill_rect(11, 10, 34, 9, INK);
    TEXT(13, 11, buf, DIM);
    snprintf(buf, sizeof(buf), "%02d AC", s->count);
    fill_rect(195, 10, 33, 9, INK);
    TEXT(197, 11, buf, DIM);
    edge_planes(f);
    for (int k = 0; k <= s->count; k++) {
        bool focus = (k == s->count);
        if ((!focus && k == f->focus) || (focus && f->focus < 0)) continue;
        int i = focus ? f->focus : k;
        const aircraft_t *a = &s->planes[i];
        const pose_t *p = &poses[i];
        int px = (p->x8+4)/8, py = (p->y8+4)/8;
        uint16_t c = focus ? AMBER : (a->alt_m != NO_ALT && a->alt_m < 3000 ? RGB(140, 202, 239) : ICE);
        if (!cfg->hide_trail)
            draw_fading_trail(a, (float)range, focus ? 255 : 84, focus ? 192 : 246, focus ? 53 : 198,
                              40, 220);
        if (!cfg->hide_trail && a->hdg >= 0)
            draw_line_alpha(cx+lroundf(a->dx_km*scale), cy+lroundf(a->dy_km*scale), px, py,
                            focus ? 255 : 84, focus ? 192 : 246, focus ? 53 : 198, 125);
        if (a->hdg < 0)
            draw_rect(px - 2, py - 2, 5, 5, c);
        else
            aircraft_symbol(p->x8, p->y8, a->hdg, focus, c);
    }
    draw_tags(f);
}

static void caption_right(int y, const char *s, uint16_t ink) {
    typeset(&caption, RIGHT - line_width(&caption, s, 1), y, s, 1, ink);
}

static void metric(int y, const char *label, const char *unit, const char *value) {
    typeset(&caption, LEFT, y, label, 2, MUTED);
    caption_right(y + 20, unit, MUTED);
    typeset(&reading, LEFT, y + 14, value, 2, PAPER);
}

static void panel(const frame_t *f, const config_t *cfg, int64_t ms) {
    const snapshot_t *s = &f->sky;
    static const char *names[] = {"DEMO", "WI-FI", "SYNC", "LIVE",
                                  "STALE", "FEED ERR", "TOO BIG", "NVS ERR"};
    const char *mode = (f->mode == LIVE && s->simulation) ? "TEST" : names[f->mode];
    uint16_t lamp = f->mode == LIVE && !s->simulation ? MINT : AMBER;
    char b[32];
    fill_rect(241, 0, 79, 240, PANEL_BG);
    fill_rect(240, 0, 1, 240, RULE);
    if (g_strip_y0 < 48) {
        typeset(&caption, LEFT, 9, "*", 1, lamp);
        typeset(&caption, LEFT + 9, 9, mode, 2, lamp);
        if (f->mode == LIVE) {
            int age = (ms - s->received_ms) / 1000;
            snprintf(b, sizeof(b), "%ds", age < 0 ? 0 : age);
            caption_right(9, b, MUTED);
            time_t stamp = (time_t)s->epoch + age + cfg->utc_minutes * 60;
            struct tm t;
            gmtime_r(&stamp, &t);
            snprintf(b, sizeof(b), "%02d:%02d", t.tm_hour, t.tm_min);
        } else if (f->mode == DEMO) {
            snprintf(b, sizeof(b), "%02d:%02d", (int)(ms / 60000 % 100), (int)(ms / 1000 % 60));
        } else
            strcpy(b, "--:--");
        typeset(&reading, LEFT, 26, b, 3, PAPER);
        return;
    }
    fill_rect(LEFT, 50, RIGHT - LEFT, 1, RULE);
    if (f->focus < 0) {
        if (f->mode == LIVE) {
            typeset(&caption, LEFT, 65, f->edge_mask ? "INBOUND" : "CLEAR SKY", 1, PAPER);
        } else {
            typeset(&caption, LEFT, 65, "WAITING", 1, PAPER);
            typeset(&caption, LEFT, 85, "CHECK", 1, MUTED);
            typeset(&caption, LEFT, 99, f->mode == CONNECTING ? "WI-FI" : "RECEIVER", 1, MUTED);
        }
        return;
    }
    const aircraft_t *a = &s->planes[f->focus];
    typeset(&identity, LEFT, 61, a->callsign, 1, AMBER);
    if (a->route[0]) {
        char origin[4] = {0};
        memcpy(origin, a->route, 3);
        typeset(&caption, LEFT, 81, origin, 2, PAPER);
        typeset(&caption, RIGHT - line_width(&caption, a->route + 4, 2), 81, a->route + 4, 2, PAPER);
        typeset(&caption, 275, 81, ">", 1, MUTED);
    } else {
        typeset(&caption, LEFT, 81, "NO ROUTE", 1, MUTED);
    }
    if (f->overhead) {
        typeset(&caption, LEFT, ETA_Y, "OVERHEAD", 2, AMBER);
    } else {
        if (f->eta_seconds > 0)
            snprintf(b, sizeof(b), "T-%d:%02d", f->eta_seconds / 60, f->eta_seconds % 60);
        else
            snprintf(b, sizeof(b), "%02d/%02d", f->focus + 1, s->count);
        typeset(&caption, LEFT, ETA_Y, a->type[0] ? a->type : "---", 1, MUTED);
        caption_right(ETA_Y, b, f->eta_seconds > 0 ? AMBER : MUTED);
    }
    fill_rect(LEFT, 115, RIGHT - LEFT, 1, RULE);
    if (g_strip_y1 <= 120) return;
    int brg = ((int)lroundf(atan2f(a->dx_km, -a->dy_km) * 57.29578f) + 360) % 360;
    caption_right(126, deg_to_dir(brg), RGB(113, 206, 197));
    snprintf(b, sizeof(b), "%.1f", a->dist_km);
    metric(126, "DIST", "km", b);
    if (a->alt_m == NO_ALT) strcpy(b, "---");
    else snprintf(b, sizeof(b), "%d", a->alt_m);
    metric(164, "ALT", "m", b);
    if (a->spd_kmh < 0) strcpy(b, "---");
    else snprintf(b, sizeof(b), "%d", a->spd_kmh);
    metric(202, "SPEED", "km/h", b);
}

// A transfer spans one horizontal strip. Cover the entire previous and current
// wedge so that the trailing edge is erased, including at the 360-degree seam.
typedef struct {
    int lo, hi;
} span_t;
static void extend(span_t *p, int lo, int hi) {
    if (lo < p->lo) p->lo = lo;
    if (hi > p->hi) p->hi = hi;
}
// Include the old and new sprite, projected trail and label in the transfer.
static void pose_span(span_t *s, int y, const pose_t *p, int ax, int ay) {
    int x = p->x8 / 8, py = p->y8 / 8;
    if (y <= py+9 && y+STRIP_H > py-9) extend(s, x-9, x+10);
    if (y <= (py+1 > ay ? py+1 : ay) && y+STRIP_H > (py < ay ? py : ay))
        extend(s, x < ax ? x : ax, (x+1 > ax ? x+1 : ax) + 1);
    if (p->width && y < p->tag_y+12 && y+STRIP_H > p->tag_y)
        extend(s,p->tag_x,p->tag_x+p->width);
}
static span_t beam_span(int y, int u, int v, bool overhead) {
    span_t p = {LCD_W, 0};
    int dy = y + STRIP_H / 2 - SCOPE_CY;
    // 8 x 24 tile: max distance from tile center < 13 px. Linear forms
    // dot and cross have unit gradient, dot - cross has gradient sqrt(2).
    for (int x = 8; x < 232; x += 8) {
        int dx = x + 4 - SCOPE_CX;
        int dot = dx * u + dy * v, cross = dx * v - dy * u;
        if (dot >= -13 * 4096 && cross >= -15 * 4096 && dot - cross >= -21 * 4096) extend(&p, x, x + 8);
    }
    if (overhead && abs(dy) <= 50) extend(&p, 80, 160);
    return p;
}
static span_t previous[LCD_H / STRIP_H];
static bool initialized;
static int prev_focus, prev_count, prev_eta;
static int64_t prev_received, prev_second;
static mode_t_radar prev_mode;
static bool prev_overhead;
static uint32_t prev_edges;

#if defined(ESP_PLATFORM) || defined(TEST_PARTIAL)
static void pack_strip(int x, int w) {
    if (w == LCD_W) return;
    for (int j = 0; j < STRIP_H; j++)
        memmove(g_strip_buf + j * w, g_strip_buf + j * LCD_W + x, w * sizeof(uint16_t));
}
#endif
#ifdef TEST_PARTIAL
static uint16_t canvas[LCD_W * LCD_H];
static unsigned sent;
#endif
void display_frame(const frame_t *f, const config_t *cfg, int64_t ms) {
    float angle = (ms % 6000) * .0010471975512f - 1.5707963f;
    int u = lroundf(cosf(angle) * 4096), v = lroundf(sinf(angle) * 4096);
    int64_t second = (ms - f->sky.received_ms) / 1000;
    // A live snapshot is immutable until replaced by the network task.
    bool changed = f->mode != prev_mode || f->mode == DEMO ||
                f->sky.received_ms != prev_received || f->sky.count != prev_count ||
                f->edge_mask != prev_edges || f->focus != prev_focus || f->overhead != prev_overhead;
    bool full = !initialized || changed;
    bool motion = update_poses(f,cfg,ms,changed || last_plot < 0);
#ifdef ESP_PLATFORM
    extern bool copying;
    extern void stream(const void *, int);
    if (copying) full = true;
    bool pending = false;
#elif defined(TEST_PARTIAL)
    sent = 0;
#else
    full = true;
#endif
    int buf = 0;
    for (int y = 0; y < LCD_H; y += STRIP_H) {
        int k = y / STRIP_H;
        span_t cur = beam_span(y, u, v, f->overhead), p = cur;
        if (initialized) extend(&p, previous[k].lo, previous[k].hi);
        previous[k] = cur;
        if (full) p = (span_t){0, LCD_W};
        if (!full && motion) {
            for (int i = 0; i < pose_count; ++i) {
                const pose_t *a = &prior[i], *b = &poses[i];
                if (a->x8 == b->x8 && a->y8 == b->y8 && a->tag_x == b->tag_x &&
                    a->tag_y == b->tag_y && a->width == b->width) continue;
                float scale = (float)SCOPE_RAD / cfg->range_km;
                int ax = SCOPE_CX + lroundf(f->sky.planes[i].dx_km*scale);
                int ay = SCOPE_CY + lroundf(f->sky.planes[i].dy_km*scale);
                pose_span(&p,y,a,ax,ay);
                pose_span(&p,y,b,ax,ay);
            }
        }
        bool clock = y < 48 && second != prev_second;
        bool eta = y <= ETA_Y + 8 && y + STRIP_H > ETA_Y - 1 && f->eta_seconds != prev_eta;
        if (clock || eta) extend(&p, 240, LCD_W);
        if (p.hi <= p.lo) continue;
        g_strip_y0 = y;
        g_strip_y1 = y + STRIP_H;
        g_strip_buf = g_strip_bufs[buf];
        buf ^= 1;
        if (p.lo < 240) {
            fill_rect(0, y, 240, STRIP_H, INK);
            scope(f, cfg, ms, u, v);
        }
        if (p.hi > 240) panel(f, cfg, ms);
#ifdef ESP_PLATFORM
        if (copying) stream(g_strip_buf, LCD_W * STRIP_H * 2);
        pack_strip(p.lo, p.hi - p.lo);
        if (pending)
            ESP_ERROR_CHECK(xSemaphoreTake(g_dma_done_sem, pdMS_TO_TICKS(500)) ? ESP_OK
                                                                               : ESP_ERR_TIMEOUT);
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(g_panel, p.lo, y, p.hi, g_strip_y1, g_strip_buf));
        pending = true;
#elif defined(TEST_PARTIAL)
        int w = p.hi - p.lo;
        sent += w * STRIP_H;
        pack_strip(p.lo, w);
        for (int j = 0; j < STRIP_H; j++)
            memcpy(canvas + (y + j) * LCD_W + p.lo, g_strip_buf + j * w, w * 2);
#else
        fwrite(g_strip_buf, sizeof(uint16_t), LCD_W * STRIP_H, stdout);
#endif
    }
#ifdef ESP_PLATFORM
    if (pending)
        ESP_ERROR_CHECK(xSemaphoreTake(g_dma_done_sem, pdMS_TO_TICKS(500)) ? ESP_OK : ESP_ERR_TIMEOUT);
#endif
    initialized = true;
    prev_second = second;
    prev_received = f->sky.received_ms;
    prev_count = f->sky.count;
    prev_edges = f->edge_mask;
    prev_focus = f->focus;
    prev_overhead = f->overhead;
    prev_eta = f->eta_seconds;
    prev_mode = f->mode;
}
