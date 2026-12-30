#pragma once
#include "flight.h"
#ifdef ESP_PLATFORM
#include "nvs.h"
#endif

#define VIEW_MAX 5600
#define LABEL_BYTES 4096
#define VIEW_BYTES (MAP_BYTES + LABEL_BYTES)
// pixels must have VIEW_BYTES capacity.
bool view_decode(config_t *cfg, const uint8_t *data, size_t len, uint8_t *pixels);
#ifdef ESP_PLATFORM
uint32_t view_load(nvs_handle_t store, config_t *cfg);
bool view_receive(nvs_handle_t store, const char *cmd, char *reply, size_t size);
#endif
