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
// Compact 7x7 directional chevron for background (non-focused) traffic — never blobs up!
static void draw_mini_chevron(int cx, int cy, int hdg_deg, uint16_t c) {
    if (cy + 6 < g_strip_y0 || cy - 6 >= g_strip_y1) return;
    float rad = hdg_deg * 0.01745329f;
    int32_t fx = (int32_t)(sinf(rad) * 256.0f);
    int32_t fy = (int32_t)(-cosf(rad) * 256.0f);
    int32_t rx = (int32_t)(cosf(rad) * 256.0f);
    int32_t ry = (int32_t)(sinf(rad) * 256.0f);

#define MTX(u, v) (cx + (((u) * rx + (v) * fx + 128) >> 8))
#define MTY(u, v) (cy + (((u) * ry + (v) * fy + 128) >> 8))

    int nx = MTX(0, 4), ny = MTY(0, 4);
    int lx = MTX(-3, -3), ly = MTY(-3, -3);
    int rxx = MTX(3, -3), ryy = MTY(3, -3);
    int tx = MTX(0, -1), ty = MTY(0, -1);

    draw_line(nx, ny, lx, ly, c);
    draw_line(nx, ny, rxx, ryy, c);
    draw_line(nx, ny, tx, ty, c);
    draw_line(lx, ly, tx, ty, c);
    draw_line(rxx, ryy, tx, ty, c);

#undef MTX
#undef MTY
}

// Full 13x13 rotated jetliner silhouette + corner lock reticle for the single active carousel target!
static void draw_hero_jet(int cx, int cy, int hdg_deg, uint16_t c) {
    if (cy + 12 < g_strip_y0 || cy - 12 >= g_strip_y1) return;
    float rad = hdg_deg * 0.01745329f;
    int32_t fx = (int32_t)(sinf(rad) * 256.0f);
    int32_t fy = (int32_t)(-cosf(rad) * 256.0f);
    int32_t rx = (int32_t)(cosf(rad) * 256.0f);
    int32_t ry = (int32_t)(sinf(rad) * 256.0f);

#define TX(u, v) (cx + (((u) * rx + (v) * fx + 128) >> 8))
#define TY(u, v) (cy + (((u) * ry + (v) * fy + 128) >> 8))
#define CLINE(u0, v0, u1, v1)                                                                          \
    do {                                                                                               \
        int _x0 = TX(u0, v0), _y0 = TY(u0, v0), _x1 = TX(u1, v1), _y1 = TY(u1, v1);                    \
        if (_x0 >= SCOPE_X0 && _x0 <= SCOPE_X1 && _x1 >= SCOPE_X0 && _x1 <= SCOPE_X1 &&                \
            _y0 >= SCOPE_Y0 && _y0 <= SCOPE_Y1 && _y1 >= SCOPE_Y0 && _y1 <= SCOPE_Y1) {                \
            draw_line(_x0, _y0, _x1, _y1, c);                                                          \
        }                                                                                              \
    } while (0)

    CLINE(0, 6, 0, -5);
    CLINE(-1, 3, -1, -3);
    CLINE(1, 3, 1, -3);
    CLINE(0, 2, -6, -1);
    CLINE(0, 1, -6, -2);
    CLINE(0, 2, 6, -1);
    CLINE(0, 1, 6, -2);
    CLINE(-3, -4, 3, -4);
    CLINE(-2, -5, 2, -5);

    int r = 9, b = 3;
    int x0 = cx - r, x1 = cx + r, y0 = cy - r, y1 = cy + r;
    if (x0 >= SCOPE_X0 && x1 <= SCOPE_X1 && y0 >= SCOPE_Y0 && y1 <= SCOPE_Y1) {
        fill_rect(x0, y0, b, 1, c);
        fill_rect(x0, y0, 1, b, c);
        fill_rect(x1 - b + 1, y0, b, 1, c);
        fill_rect(x1, y0, 1, b, c);
        fill_rect(x0, y1, b, 1, c);
        fill_rect(x0, y1 - b + 1, 1, b, c);
        fill_rect(x1 - b + 1, y1, b, 1, c);
        fill_rect(x1, y1 - b + 1, 1, b, c);
    }

#undef CLINE
#undef TX
#undef TY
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

#include "digits.h"

static void number(int x, int y, const char *s, uint16_t color) {
    if (y + 16 <= g_strip_y0 || y >= g_strip_y1) return;
    uint16_t c = (color >> 8) | (color << 8);
    for (; *s; s++, x += 12) {
        int id = *s == ':' ? 10 : *s == '-' ? 11 : *s == '.' ? 12 : *s - '0';
        if (id < 0 || id > 12) continue;
        for (int j = 0; j < 16; j++)
            for (int i = 0; i < 10; i++) {
                int val = digits[id][j * 5 + i / 2];
                int a = ((i & 1) ? (val & 15) : (val >> 4)) * 17;
                if (a)
                    put_px(x + i, y + j,
                           blend_be(RGB(11, 22, 36), c >> 8, (c >> 3) & 252, (c << 3) & 248, a));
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
        const uint16_t palette[] = {RGB(9, 14, 34), RGB(44, 93, 117), RGB(103, 100, 163),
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
            if (cross < 0 || cross >= dot) continue;
            int a = 92 - 92 * cross / dot;
            row[dx] = blend_be(row[dx], f->overhead ? 255 : 66, 255, 172, a * a / 92);
        }
    }
    if (square) {
        draw_rect(8, 8, 224, 224, RGB(75, 77, 127));
        for (int i = 1; i <= 4; i++) {
            int z = (i * 107 + 2) / 4;
            draw_rect(cx - z, cy - z, z * 2 + 1, z * 2 + 1,
                      cfg->map ? RGB(42, 46, 79) : RGB(28, 92, 83));
        }
        for (int i = -10; i <= 10; i++) {
            int tick = (i % 5 == 0) ? 5 : 2;
            fill_rect(cx + i * 10, 8, 1, tick, DIM);
            fill_rect(cx + i * 10, 232 - tick, 1, tick, DIM);
            fill_rect(8, cy + i * 10, tick, 1, DIM);
            fill_rect(232 - tick, cy + i * 10, tick, 1, DIM);
        }
    } else {
        for (int i = 1; i <= 4; i++)
            draw_circle_alpha(cx, cy, (107 * i + 2) / 4, 85, 218, 184, i == 4 ? 200 : 102);
        for (int j = 0; j < 72; j++) {
            static int8_t ticks[72][2];
            if (!ticks[j][0] && !ticks[j][1]) {
                ticks[j][0] = lroundf(111 * cosf(j * .08726646f));
                ticks[j][1] = lroundf(111 * sinf(j * .08726646f));
            }
            int x = ticks[j][0], y = ticks[j][1];
            if (!(j % 6))
                draw_line(cx + x, cy + y, cx + x * 107 / 111, cy + y * 107 / 111, MINT);
            else
                put_px(cx + x, cy + y, DIM);
        }
    }
    int den = square ? (abs(u) > abs(v) ? abs(u) : abs(v)) : 256;
    draw_line(cx, cy, cx + u * (square ? 111 : r) / den, cy + v * (square ? 111 : r) / den,
              f->overhead ? AMBER : MINT);
    if (f->overhead)
        draw_circle_alpha(cx, cy, 5 + (ms % 1600) / 50, 255, 181, 64, 235 - (ms % 1600) / 7);
    fill_rect(cx - 1, cy - 1, 3, 3, ICE);
    fill_rect(115, 6, 11, 10, INK);
    fill_rect(115, 224, 11, 11, INK);
    fill_rect(6, 115, 10, 11, INK);
    fill_rect(226, 115, 10, 11, INK);
    fill_rect(8, 8, 32, 10, INK);
    fill_rect(200, 8, 32, 10, INK);
    fill_rect(8, 222, 39, 10, INK);
    fill_rect(201, 222, 31, 10, INK);
    TEXT(118, 7, "N", ICE);
    TEXT(118, 226, "S", ICE);
    TEXT(8, 117, "W", ICE);
    TEXT(228, 117, "E", ICE);
    char buf[24];
    snprintf(buf, sizeof(buf), "%dKM", range);
    TEXT(9, 9, buf, DIM);
    snprintf(buf, sizeof(buf), "%02d AC", s->count);
    TEXT(202, 9, buf, MINT);
    TEXT(9, 224, cfg->map ? "MAP ON" : "GRID", DIM);
    TEXT(203, 224, "N UP", DIM);
    for (int k = 0; k <= s->count; k++) {
        bool focus = (k == s->count);
        if ((!focus && k == f->focus) || (focus && f->focus < 0)) continue;
        const aircraft_t *a = &s->planes[focus ? f->focus : k];
        int px = cx + lroundf(a->dx_km * scale), py = cy + lroundf(a->dy_km * scale);
        if (px < 15) px = 15;
        if (px > 224) px = 224;
        if (py < 15) py = 15;
        if (py > 224) py = 224;
        uint16_t c = focus ? AMBER : (a->alt_m != NO_ALT && a->alt_m < 3000 ? RGB(255, 151, 100) : ICE);
        if (!cfg->hide_trail)
            draw_fading_trail(a, (float)range, focus ? 255 : 84, focus ? 192 : 246, focus ? 53 : 198,
                              40, 220);
        if (a->hdg < 0)
            draw_rect(px - 2, py - 2, 5, 5, c);
        else if (focus)
            draw_hero_jet(px, py, a->hdg, c);
        else
            draw_mini_chevron(px, py, a->hdg, c);
        if (focus && py + 24 >= g_strip_y0 && py - 24 < g_strip_y1) {
            int w = strlen(a->callsign) * 6 + 6, x = px + 13;
            if (x + w > 232) x = px - w - 13;
            int y = py < 25 ? py + 10 : py > 214 ? py - 20 : py - 5;
            // Prefer a callout that does not cover a place name or a second aircraft.
            int best = 100000;
            for (int h = 0; h < 2; h++)
                for (int vpos = -1; vpos <= 1; vpos++) {
                    int xx = h ? px - w - 13 : px + 13, yy = py - 5 + vpos * 14;
                    if (xx < 8 || xx + w > 232 || yy < 18 || yy + 11 > 222) continue;
                    int cost = h + abs(vpos) * 4;
                    for (int j = 0; j < s->count; j++) {
                        if (j == f->focus) continue;
                        int ax = cx + lroundf(s->planes[j].dx_km * scale),
                            ay = cy + lroundf(s->planes[j].dy_km * scale);
                        if (ax >= xx - 5 && ax <= xx + w + 5 && ay >= yy - 5 && ay <= yy + 16)
                            cost += 1000;
                    }
                    if (cfg->map)
                        for (int ty = yy; ty < yy + 11; ty += 2)
                            for (int tx = xx; tx < xx + w; tx += 2) {
                                int k = (ty - 8) * 224 + tx - 8;
                                if (((cfg->map[k / 4] >> ((k % 4) * 2)) & 3) == 3) cost += 3;
                            }
                    if (cost < best) {
                        best = cost;
                        x = xx;
                        y = yy;
                    }
                }
            if (abs(y + 5 - py) > 6)
                draw_line(px + (x < px ? -8 : 8), py, x < px ? x + w - 1 : x, y + 5, AMBER);
            fill_rect(x, y, w, 11, AMBER);
            TEXT(x + 3, y + 2, a->callsign, INK);
        }
    }
}

static void panel(const frame_t *f, const config_t *cfg, int64_t ms) {
    const snapshot_t *s = &f->sky;
    static const char *names[] = {"DEMO",  "WIFI",     "SYNC",    "LIVE",
                                  "STALE", "FEED ERR", "TOO BIG", "NVS ERR"};
    const char *mode = (f->mode == LIVE && s->simulation) ? "TEST" : names[f->mode];
    uint16_t lamp = f->mode == LIVE && !s->simulation ? MINT : AMBER;
    char b[32];
    fill_rect(241, 0, 79, 240, RGB(11, 22, 36));
    fill_rect(240, 0, 1, 240, RULE);
    fill_rect(249, 10, 5, 7, lamp);
    TEXT(261, 10, mode, lamp);
    if (f->mode == LIVE) {
        time_t stamp = (time_t)s->epoch + (ms - s->received_ms) / 1000 + cfg->utc_minutes * 60;
        struct tm t;
        gmtime_r(&stamp, &t);
        snprintf(b, sizeof(b), "%02d:%02d", t.tm_hour, t.tm_min);
    } else if (f->mode == DEMO) {
        snprintf(b, sizeof(b), "%02d:%02d", (int)(ms / 60000 % 100), (int)(ms / 1000 % 60));
    } else
        strcpy(b, "--:--");
    number(250, 25, b, ICE);
    if (f->mode == DEMO)
        strcpy(b, "RUN  MM:SS");
    else if (f->mode == LIVE)
        snprintf(b, sizeof(b), "RX  %02d SEC", (int)((ms - s->received_ms) / 1000));
    else
        strcpy(b, "NO SIGNAL");
    TEXT(249, 47, b, DIM);
    fill_rect(249, 61, 62, 1, RULE);
    if (f->focus < 0) {
        TEXT(249, 80, f->mode == LIVE ? "CLEAR SKY" : "WAITING", ICE);
        if (f->mode == LIVE) return;
        TEXT(249, 104, "CHECK", DIM);
        TEXT(249, 117, f->mode == CONNECTING ? "WI-FI" : "RECEIVER", DIM);
        TEXT(249, 220, "YOKE / C3", MINT);
        return;
    }
    const aircraft_t *a = &s->planes[f->focus];
    if (f->overhead)
        strcpy(b, "OVERHEAD");
    else if (f->eta_seconds > 0)
        snprintf(b, sizeof(b), "T- %02d:%02d", f->eta_seconds / 60, f->eta_seconds % 60);
    else
        snprintf(b, sizeof(b), "FLT %02d/%02d", f->focus + 1, s->count);
    TEXT(249, 71, b, AMBER);
    TEXT(249, 85, a->callsign, ICE);
    TEXT(249, 99, a->route[0] ? a->route : "--- ---", MINT);
    TEXT(249, 112, a->type[0] ? a->type : "TYPE N/A", DIM);
    fill_rect(249, 126, 62, 1, RULE);
    int brg = ((int)lroundf(atan2f(a->dx_km, -a->dy_km) * 57.29578f) + 360) % 360;
    snprintf(b, sizeof(b), "DIST KM %s", deg_to_dir(brg));
    TEXT(249, 136, b, DIM);
    snprintf(b, sizeof(b), "%.1f", a->dist_km);
    number(249, 148, b, AMBER);
    TEXT(249, 174, "ALT M", DIM);
    if (a->alt_m == NO_ALT)
        strcpy(b, "---");
    else
        snprintf(b, sizeof(b), "%d", a->alt_m);
    number(249, 186, b, ICE);
    TEXT(249, 211, "GS KM/H", DIM);
    if (a->spd_kmh < 0)
        strcpy(b, "---");
    else
        snprintf(b, sizeof(b), "%d", a->spd_kmh);
    TEXT(249, 224, b, MINT);
}

void display_frame(const frame_t *f, const config_t *cfg, int64_t ms) {
    float angle = (ms % 5000) * .001256637f - 1.5707963f;
    int u = lroundf(cosf(angle) * 256), v = lroundf(sinf(angle) * 256);
    for (int y = 0; y < LCD_H; y += STRIP_H) {
        g_strip_y0 = y;
        g_strip_y1 = y + STRIP_H;
        g_strip_buf = g_strip_bufs[(y / STRIP_H) % 2];
        fill_rect(0, y, LCD_W, STRIP_H, INK);
        scope(f, cfg, ms, u, v);
        panel(f, cfg, ms);
#ifdef ESP_PLATFORM
        if (y)
            ESP_ERROR_CHECK(xSemaphoreTake(g_dma_done_sem, pdMS_TO_TICKS(500)) ? ESP_OK
                                                                               : ESP_ERR_TIMEOUT);
        extern bool copying;
        extern void stream(const void *, int);
        if (copying) stream(g_strip_buf, LCD_W * STRIP_H * 2);
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(g_panel, 0, y, LCD_W, g_strip_y1, g_strip_buf));
#else
        fwrite(g_strip_buf, sizeof(uint16_t), LCD_W * STRIP_H, stdout);
#endif
    }
#ifdef ESP_PLATFORM
    ESP_ERROR_CHECK(xSemaphoreTake(g_dma_done_sem, pdMS_TO_TICKS(500)) ? ESP_OK : ESP_ERR_TIMEOUT);
#endif
}
