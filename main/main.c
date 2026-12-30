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
#define CONFIG_BYTES 768

static config_t cfg = {.range_km = 45, .brightness = 65};
static SemaphoreHandle_t lock;
static EventGroupHandle_t wifi_events;
static frame_t state, frame;
static snapshot_t next;
static nvs_handle_t store;
static bool storage_ok;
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
        esp_err_t e = nvs_erase_key(store, "settings");
        if (e != ESP_OK && e != ESP_ERR_NVS_NOT_FOUND) return false;
    } else {
        config_t check;
        if (strncmp(line, "SET ", 4) || !config_parse(line + 4, &check)) return false;
        if (nvs_set_str(store, "settings", line + 4) != ESP_OK) return false;
    }
    return nvs_commit(store) == ESP_OK;
}

static void usb_task(void *arg) {
    usb_serial_jtag_driver_config_t usb = {.rx_buffer_size = 1024, .tx_buffer_size = 256};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    char line[CONFIG_BYTES + 4];
    size_t n = 0;
    bool invalid = false;
    for (;;) {
        uint8_t ch;
        if (usb_serial_jtag_read_bytes(&ch, 1, pdMS_TO_TICKS(500)) != 1) continue;
        if (ch == '\r') continue;
        if (ch != '\n') {
            if (n + 1 >= sizeof(line) || !ch)
                invalid = true;
            else
                line[n++] = ch;
            continue;
        }
        line[n] = 0;
        bool ok = !invalid && save_config(line);
        const char *reply = ok ? "YOKE OK\n" : "YOKE ERROR\n";
        usb_serial_jtag_write_bytes(reply, strlen(reply), pdMS_TO_TICKS(500));
        if (ok) {
            vTaskDelay(pdMS_TO_TICKS(500));
            esp_restart();
        }
        n = 0;
        invalid = false;
    }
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
    wifi_config_t sta = {0};
    memcpy(sta.sta.ssid, cfg.ssid, strlen(cfg.ssid));
    memcpy(sta.sta.password, cfg.password, strlen(cfg.password));
    sta.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
    ESP_ERROR_CHECK(esp_wifi_start());
}

static mode_t_radar fetch_snapshot(void) {
    esp_http_client_config_t options = {.url = cfg.url,
                                        .timeout_ms = 3500,
                                        .disable_auto_redirect = true,
                                        .buffer_size = 1024,
                                        .buffer_size_tx = 512};
    esp_http_client_handle_t h = esp_http_client_init(&options);
    if (!h) return BAD_FEED;
    mode_t_radar result = BAD_FEED;
    char *body = NULL;
    if (esp_http_client_open(h, 0) != ESP_OK) goto done;
    int64_t size = esp_http_client_fetch_headers(h);
    if (size < 0 || esp_http_client_get_status_code(h) != 200) goto done;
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
    double previous = 0;
    int failures = 0, unchanged = 0;
    for (;;) {
        if (!(xEventGroupGetBits(wifi_events) & ONLINE)) {
            set_mode(CONNECTING);
            previous = 0;
            esp_wifi_connect();
            if (!(xEventGroupWaitBits(wifi_events, ONLINE, pdFALSE, pdFALSE, pdMS_TO_TICKS(10000)) &
                  ONLINE))
                continue;
            set_mode(WAITING);
        }
        mode_t_radar result = fetch_snapshot();
        if (!(xEventGroupGetBits(wifi_events) & ONLINE)) continue;
        if (result == LIVE) {
            failures = 0;
            // A static file is not a live feed. Require two advancing snapshots.
            if (next.epoch != previous) unchanged = 0;
            if (previous == 0 || next.epoch < previous)
                set_mode(WAITING);
            else if (next.epoch > previous) {
                next.received_ms = millis();
                xSemaphoreTake(lock, portMAX_DELAY);
                if (state.mode == LIVE && next.received_ms - state.sky.received_ms < EXPIRE_MS)
                    remember_trails(&next, &state.sky);
                state.sky = next;
                state.mode = LIVE;
                xSemaphoreGive(lock);
            } else if (++unchanged == 5)
                set_mode(STALE);
            previous = next.epoch;
        } else {
            set_mode(result);
            previous = 0;
            if (failures < 3) failures++;
        }
        vTaskDelay(pdMS_TO_TICKS(4000 << failures));
    }
}

void app_main(void) {
    lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(lock ? ESP_OK : ESP_ERR_NO_MEM);
    storage_ok = nvs_flash_init() == ESP_OK && nvs_open("yoke_flight", NVS_READWRITE, &store) == ESP_OK;
    state.mode = STORAGE_ERROR;
    if (storage_ok) {
        char json[CONFIG_BYTES];
        size_t len = sizeof(json);
        esp_err_t e = nvs_get_str(store, "settings", json, &len);
        if (e == ESP_ERR_NVS_NOT_FOUND)
            state.mode = DEMO;
        else if (e == ESP_OK && config_parse(json, &cfg))
            state.mode = CONNECTING;
    }
    bool demo = state.mode == DEMO;
    display_init(cfg.brightness);
    ESP_ERROR_CHECK(xTaskCreate(usb_task, "setup", 6144, NULL, 3, NULL) == pdPASS ? ESP_OK
                                                                                  : ESP_ERR_NO_MEM);
    if (!demo && state.mode == CONNECTING)
        ESP_ERROR_CHECK(xTaskCreate(network_task, "feed", 10240, NULL, 3, NULL) == pdPASS
                            ? ESP_OK
                            : ESP_ERR_NO_MEM);
    for (;;) {
        int64_t start = millis();
        xSemaphoreTake(lock, portMAX_DELAY);
        frame = state;
        xSemaphoreGive(lock);
        if (demo) make_demo(&frame.sky, start, cfg.range_km);
        prepare_frame(&frame, start);
        display_frame(&frame, &cfg, start);
        int64_t spare = 50 - (millis() - start);
        vTaskDelay(spare >= 10 ? pdMS_TO_TICKS(spare) : 1);
    }
}
