#include "flight.h"
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "driver/usb_serial_jtag.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "nvs.h"

#define ONLINE BIT0
#include "esp_netif_sntp.h"
#include "esp_crt_bundle.h"
#include "wifi_slots.h"
#include <stdio.h>
#include <time.h>
#include <math.h>
#include "view.h"
#include <inttypes.h>
#define CONFIG_BYTES 768
static nvs_handle_t store;
static bool storage_ok;
static uint32_t view_crc;
static volatile int diagnostic, fetches;
static int fps;
bool copying;
static config_t cfg = {.range_km = 45, .brightness = 65, .alert_km = 5};
void stream(const void *data, int n) {
    const char *p = data;
    while (n > 0) {
        int count = usb_serial_jtag_write_bytes(p, n > 512 ? 512 : n, pdMS_TO_TICKS(300));
        if (count <= 0) break;
        p += count;
        n -= count;
    }
}

static SemaphoreHandle_t lock;
static EventGroupHandle_t wifi_events;
static frame_t state, frame;
static snapshot_t next;
static int64_t millis(void) { return esp_timer_get_time() / 1000; }

static void set_mode(mode_t_radar mode) {
    xSemaphoreTake(lock, portMAX_DELAY);
    state.mode = mode;
    xSemaphoreGive(lock);
}

// No remote configuration service. Only the physical USB link accepts changes.
static bool save_config(const char *line) {
    if (!storage_ok) return false;
    if (!strcmp(line, "RESET")) {
        esp_err_t e = nvs_erase_key(store, "view");
        if (e != ESP_OK && e != ESP_ERR_NVS_NOT_FOUND) return false;
        e = nvs_erase_key(store, "settings");
        if (e != ESP_OK && e != ESP_ERR_NVS_NOT_FOUND) return false;
    } else {
        config_t check;
        if (strncmp(line, "SET ", 4) || !config_parse(line + 4, &check)) return false;
        esp_err_t e = nvs_erase_key(store, "view");
        if (e != ESP_OK && e != ESP_ERR_NVS_NOT_FOUND) return false;
        if (nvs_set_str(store, "settings", line + 4) != ESP_OK) return false;
    }
    return nvs_commit(store) == ESP_OK;
}

static int command(void) {
    static char line[CONFIG_BYTES + 4];
    static unsigned pos;
    static bool invalid;
    uint8_t buf[128];
    int count = usb_serial_jtag_read_bytes(buf, sizeof(buf), 0);
    for (int i = 0; i < count; i++) {
        if (buf[i] == '\r') continue;
        if (buf[i] != '\n') {
            if (pos >= sizeof(line) - 1 || buf[i] == 0)
                invalid = true;
            else
                line[pos++] = buf[i];
            continue;
        }
        line[pos] = 0;
        pos = 0;
        if (invalid) {
            invalid = false;
            continue;
        }
        if (!line[0]) continue;
        if (!strcmp(line, "FLT?")) return 1;
        if (!strcmp(line, "FLT FRAME")) return 2;
        char reply[144];
        bool restart = false;
        if (!strcmp(line, "VIEW?")) {
            snprintf(reply, sizeof(reply),
                     "VIEW %08" PRIx32 " range=%d style=%s map=%d trails=%d alert=%d mode=%d", view_crc,
                     cfg.range_km, cfg.circle ? "circle" : "square", cfg.map != NULL, !cfg.hide_trail,
                     cfg.alert_km, state.mode);
        } else if (!strcmp(line, "RESET") || !strncmp(line, "SET ", 4)) {
            restart = save_config(line);
            strcpy(reply, restart ? "YOKE OK" : "YOKE ERROR");
            memset(line, 0, sizeof(line));
        } else if (!strcmp(line, "COMMIT") || !strncmp(line, "HEX ", 4) ||
                   !strncmp(line, "BEGIN ", 6)) {
            if (!storage_ok)
                strcpy(reply, "ERR storage");
            else
                restart = view_receive(store, line, reply, sizeof(reply));
        } else
            continue;
        stream(reply, strlen(reply));
        stream("\n", 1);
        if (restart) {
            vTaskDelay(pdMS_TO_TICKS(500));
            esp_restart();
        }
    }
    return 0;
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t event, void *data) {
    if (base == IP_EVENT && event == IP_EVENT_STA_GOT_IP) xEventGroupSetBits(wifi_events, ONLINE);
    if (base == WIFI_EVENT && event == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, ONLINE);
        set_mode(CONNECTING);
    }
}

static void connect_wifi(void) {
    wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(wifi_events ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = 0;
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    if (strncmp(cfg.url, "https://", 8)) return;
    esp_sntp_config_t ntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("ntp.aliyun.com");
    ntp.start = false;
    ESP_ERROR_CHECK(esp_netif_sntp_init(&ntp));
}

static mode_t_radar fetch_snapshot(void) {
    esp_http_client_config_t options = {
        .url = cfg.url,
        .timeout_ms = 9000,
        .crt_bundle_attach = !strncmp(cfg.url, "https://", 8) ? esp_crt_bundle_attach : NULL,
        .disable_auto_redirect = true,
        .buffer_size = 1024,
        .buffer_size_tx = 512};
    esp_http_client_handle_t h = esp_http_client_init(&options);
    if (!h) return BAD_FEED;
    mode_t_radar result = BAD_FEED;
    char *body = NULL;
    diagnostic = esp_http_client_open(h, 0);
    if (diagnostic != ESP_OK) goto done;
    int64_t size = esp_http_client_fetch_headers(h);
    diagnostic = esp_http_client_get_status_code(h);
    if (size < 0 || diagnostic != 200) goto done;
    if (size > MAX_FEED) {
        result = TOO_LARGE;
        goto done;
    }
    int capacity = size ? (int)size : MAX_FEED;
    body = malloc(capacity + 1);
    if (!body) {
        result = TOO_LARGE;
        goto done;
    }
    int n = 0;
    while (n < capacity) {
        int got = esp_http_client_read(h, body + n, capacity - n);
        if (got <= 0) break;
        n += got;
        if (esp_http_client_is_complete_data_received(h)) break;
    }
    body[n] = 0;
    if (!esp_http_client_is_complete_data_received(h)) {
        if (n == capacity) result = TOO_LARGE;
        goto done;
    }
    if (!memchr(body, 0, n) && parse_feed(body, &cfg, &next)) result = LIVE;
done:
    free(body);
    esp_http_client_cleanup(h);
    return result;
}

static void network_task(void *arg) {
    connect_wifi();

    int slot = 0, failures = 0;
    bool tls = !strncmp(cfg.url, "https://", 8);
    double previous = 0;
    for (;;) {
        if (!(xEventGroupGetBits(wifi_events) & ONLINE)) {
            set_mode(CONNECTING);
            wifi_slot_t *sl = &g_slots[slot];
            wifi_config_t wc = {0};
            memcpy(wc.sta.ssid, sl->ssid, strnlen(sl->ssid, sizeof wc.sta.ssid));
            memcpy(wc.sta.password, sl->pwd, strnlen(sl->pwd, sizeof wc.sta.password));
            wc.sta.threshold.authmode = sl->pwd[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
            esp_wifi_set_config(WIFI_IF_STA, &wc);
            esp_wifi_connect();
            if (!(xEventGroupWaitBits(wifi_events, ONLINE, pdFALSE, pdFALSE, pdMS_TO_TICKS(12000)) &
                  ONLINE)) {
                esp_wifi_disconnect();
                slot = (slot + 1) % g_slot_count;
                continue;
            }
            set_mode(WAITING);
            previous = 0;
            if (tls) esp_netif_sntp_start();
        }
        if (tls) {
            if (time(NULL) <= 1735689600) {
                vTaskDelay(pdMS_TO_TICKS(500));
                continue;
            }
        }
        mode_t_radar result = fetch_snapshot();
        fetches++;
        if (!(xEventGroupGetBits(wifi_events) & ONLINE)) continue;
        int64_t now = millis();
        int64_t age = tls && result == LIVE ? ((int64_t)time(NULL) - (int64_t)next.epoch) * 1000 : 0;
        if (result == LIVE && (age < -5000 || age >= (next.relative ? 75000 : EXPIRE_MS)))
            result = STALE;
        xSemaphoreTake(lock, portMAX_DELAY);
        if (result == LIVE) {
            failures = 0;
            if (!tls && (!previous || next.epoch < previous)) {
                state.mode = WAITING;
                state.sky.epoch = 0;
                state.sky.count = 0;
                state.sky.received_ms = now;
            } else if (next.epoch > previous) {
                state.mode = LIVE;
                next.received_ms = now - (age > 0 ? age : 0);
                remember_trails(&next, &state.sky);
                state.sky = next;
            } else if (state.mode == WAITING &&
                       now - state.sky.received_ms >= (next.relative ? 75000 : EXPIRE_MS))
                state.mode = STALE;
            previous = next.epoch;
        } else {
            if (++failures > 1 || state.mode != LIVE || result == STALE) {
                state.mode = result;
                previous = 0;
            }
        }
        xSemaphoreGive(lock);
        vTaskDelay(pdMS_TO_TICKS(failures > 4 ? 20000 : (tls ? 8000 : 4000)));
    }
}

void app_main(void) {
    lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(lock ? ESP_OK : ESP_ERR_NO_MEM);
    usb_serial_jtag_driver_config_t usb = {.rx_buffer_size = 1536, .tx_buffer_size = 2048};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    storage_ok = nvs_flash_init() == ESP_OK && nvs_open("yoke_flight", NVS_READWRITE, &store) == ESP_OK;
    state.mode = STORAGE_ERROR;
    if (storage_ok) {
        char json[CONFIG_BYTES];
        size_t len = sizeof(json);
        esp_err_t err = nvs_get_str(store, "settings", json, &len);
        if (err == ESP_ERR_NVS_NOT_FOUND)
            state.mode = DEMO;
        else if (err == ESP_OK && config_parse(json, &cfg)) {
            if (cfg.saved_wifi)
                load_wifi_slots_from_nvs();
            else
                add_slot("usb", cfg.ssid, cfg.password);
            if (g_slot_count) state.mode = CONNECTING;
        }
        memset(json, 0, sizeof(json));
        view_crc = view_load(store, &cfg);
    }
    bool demo = state.mode == DEMO;
    display_init(cfg.brightness);
    if (g_slot_count)
        ESP_ERROR_CHECK(xTaskCreate(network_task, "feed", 12288, NULL, 3, NULL) == pdPASS
                            ? ESP_OK
                            : ESP_ERR_NO_MEM);
    // Prioritize display deadlines above feed parsing and TLS, below Wi-Fi.
    vTaskPrioritySet(NULL, 4);
    TickType_t wake = xTaskGetTickCount();
    int frames = 0;
    int64_t last = millis();
    for (;;) {
        int64_t start = millis();
        xSemaphoreTake(lock, portMAX_DELAY);
        frame.sky = state.sky;
        frame.mode = state.mode;
        xSemaphoreGive(lock);
        if (demo) make_demo(&frame.sky, start, cfg.range_km);
        if (demo) demo_edges(&frame.sky, cfg.range_km, cfg.circle);
        prepare_frame(&frame, start, cfg.alert_km);
        int req = command();
        if (req == 1) {
            char line[256];
            int entering = 0, leaving = 0;
            for (int j = 0; j < frame.sky.n_edges; j++) {
                if (frame.edge_mask & (1u << j)) {
                    if (frame.sky.edges[j].inbound)
                        ++entering;
                    else
                        ++leaving;
                }
            }
            const aircraft_t *a = frame.focus >= 0 ? &frame.sky.planes[frame.focus] : NULL;
            int size = snprintf(
                line, sizeof line,
                "\nFLT 1 up=%lld mode=%d local=%lld source=%lld count=%d "
                "focus=%s route=%s trail=%d fps=%d gets=%d http=%d heap=%lu in=%d out=%d\n",
                start / 1000, frame.mode, (long long)time(NULL), (long long)frame.sky.epoch,
                frame.sky.count, a ? a->callsign : "-", a ? a->route : "-", a ? a->trail_n : 0, fps,
                fetches, diagnostic, (unsigned long)esp_get_free_heap_size(), entering, leaving);
            if (size > 0 && size < sizeof line) stream(line, size);
        }
        copying = req == 2;
        if (copying) stream("\nFRAME 153600\n", 14);
        display_frame(&frame, &cfg, start);
        if (copying) stream("\nFRAME END\n", 11);
        frames++;
        if (start - last >= 2500) {
            fps = (int)(frames * 1000 / (start - last));
            last = start;
            frames = 0;
        }
        // Hold a steady two-tick cadence. Never replay missed frames in a burst.
        if (xTaskDelayUntil(&wake, pdMS_TO_TICKS(20)) == pdFALSE) {
            wake = xTaskGetTickCount();
        }
    }
}
