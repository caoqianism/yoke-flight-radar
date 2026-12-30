typedef struct {
    char name[16];
    char ssid[33];
    char pwd[65];
} wifi_slot_t;
// ---- NVS Wi-Fi Credential Loader (Compatible with existing yoke_clock NVS) ----
static wifi_slot_t g_slots[4];
static int g_slot_count = 0;

static void add_slot(const char *name, const char *ssid, const char *pwd) {
    if (!ssid || !ssid[0] || g_slot_count >= 4) return;
    for (int i = 0; i < g_slot_count; i++) {
        if (strcmp(g_slots[i].ssid, ssid) == 0) return;
    }
    strncpy(g_slots[g_slot_count].name, name, sizeof(g_slots[0].name) - 1);
    strncpy(g_slots[g_slot_count].ssid, ssid, sizeof(g_slots[0].ssid) - 1);
    if (pwd) strncpy(g_slots[g_slot_count].pwd, pwd, sizeof(g_slots[0].pwd) - 1);
    g_slot_count++;
}

static void parse_blob_slot(const char *name, const uint8_t *buf, size_t len) {
    if (len < 4) return;
    char ssid[33] = {0}, pwd[65] = {0};
    size_t s_end = 0;
    while (s_end < len && s_end < 32 && buf[s_end] >= 0x20 && buf[s_end] <= 0x7E) {
        ssid[s_end] = (char)buf[s_end];
        s_end++;
    }
    if (s_end == 0) return;
    size_t p_off = 0;
    if (len >= 98 && buf[33] >= 0x20 && buf[33] <= 0x7E)
        p_off = 33;
    else if (len >= 96 && buf[32] >= 0x20 && buf[32] <= 0x7E)
        p_off = 32;
    else {
        size_t i = s_end;
        while (i < len && buf[i] == 0)
            i++;
        if (i < len && buf[i] >= 0x20 && buf[i] <= 0x7E) p_off = i;
    }
    if (p_off > 0) {
        size_t j = 0;
        while (p_off + j < len && j < 64 && buf[p_off + j] >= 0x20 && buf[p_off + j] <= 0x7E) {
            pwd[j] = (char)buf[p_off + j];
            j++;
        }
    }
    add_slot(name, ssid, pwd);
}

static void load_wifi_slots_from_nvs(void) {
    nvs_handle_t h;
    if (nvs_open("yoke_clock", NVS_READONLY, &h) != ESP_OK) return;
    const char *order[2] = {"office", "home"};
    for (int k = 0; k < 2; k++) {
        const char *nm = order[k];
        uint8_t blob[128] = {0};
        size_t blen = sizeof(blob);
        if (nvs_get_blob(h, nm, blob, &blen) == ESP_OK) parse_blob_slot(nm, blob, blen);
        char ks[24], kp1[24], kp2[24];
        snprintf(ks, sizeof(ks), "%s_ssid", nm);
        snprintf(kp1, sizeof(kp1), "%s_pwd", nm);
        snprintf(kp2, sizeof(kp2), "%s_pass", nm);
        char s[33] = {0}, p[65] = {0};
        size_t sl = sizeof(s), pl = sizeof(p);
        if (nvs_get_str(h, ks, s, &sl) == ESP_OK && s[0]) {
            if (nvs_get_str(h, kp1, p, &pl) != ESP_OK) {
                pl = sizeof(p);
                nvs_get_str(h, kp2, p, &pl);
            }
            add_slot(nm, s, p);
        }
    }
    const char *pairs[3][2] = {{"ssid2", "pwd2"}, {"ssid", "pwd"}, {"ssid", "pass"}};
    for (int i = 0; i < 3; i++) {
        char s[33] = {0}, p[65] = {0};
        size_t sl = sizeof(s), pl = sizeof(p);
        if (nvs_get_str(h, pairs[i][0], s, &sl) == ESP_OK && s[0]) {
            nvs_get_str(h, pairs[i][1], p, &pl);
            add_slot(pairs[i][0], s, p);
        }
    }
    nvs_iterator_t it = NULL;
    esp_err_t res = nvs_entry_find("nvs", "yoke_clock", NVS_TYPE_ANY, &it);
    while (res == ESP_OK) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);
        if (info.type == NVS_TYPE_BLOB && g_slot_count < 4) {
            uint8_t blob[128] = {0};
            size_t blen = sizeof(blob);
            if (nvs_get_blob(h, info.key, blob, &blen) == ESP_OK && blen >= 64) {
                parse_blob_slot(info.key, blob, blen);
            }
        }
        res = nvs_entry_next(&it);
    }
    if (it) nvs_release_iterator(it);
    nvs_close(h);
}
