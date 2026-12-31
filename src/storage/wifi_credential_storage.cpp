#include "wifi_credential_storage.h"

#include <esp_log.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdio.h>
#include <string.h>
#include <string>

static const char *TAG = "iizi_wcs";

#ifndef IIZI_LITTLEFS_BASE_PATH
#define IIZI_LITTLEFS_BASE_PATH "/littlefs"
#endif

static const char *WCS_FILE = IIZI_LITTLEFS_BASE_PATH "/__iizi.wifi";

static SemaphoreHandle_t wcs_mutex = nullptr;

static void wcs_ensure_mutex() {
  if (wcs_mutex == nullptr) {
    wcs_mutex = xSemaphoreCreateRecursiveMutex();
  }
}

struct WcsLock {
  WcsLock() {
    wcs_ensure_mutex();
    if (wcs_mutex != nullptr) {
      xSemaphoreTakeRecursive(wcs_mutex, portMAX_DELAY);
    }
  }
  ~WcsLock() {
    if (wcs_mutex != nullptr) {
      xSemaphoreGiveRecursive(wcs_mutex);
    }
  }
};

static char ssids[MAX_WIFI_CREDENTIALS][MAX_WIFI_SSID_LEN + 1];
static char passwords[MAX_WIFI_CREDENTIALS][MAX_WIFI_PASS_LEN + 1];

t_wifi_credentials wifi_credentials[MAX_WIFI_CREDENTIALS] = {
    {.ssid = ssids[0], .pass = passwords[0]},
    {.ssid = ssids[1], .pass = passwords[1]},
    {.ssid = ssids[2], .pass = passwords[2]},
    {.ssid = ssids[3], .pass = passwords[3]},
};

static void str_n_copy_with_termination(char *dst, const char *src, size_t len) {
  if (dst == nullptr || len == 0) return;
  if (src == nullptr) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, len - 1);
  dst[len - 1] = '\0';
}

bool wcs_to_json_array(JsonArray json_array) {
  WcsLock lock;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    if (wifi_credentials[c].ssid[0] == '\0') continue;

    JsonArray a = json_array.add<JsonArray>();
    // order of entries needs to be [ssid, pass]
    a.add(std::string(wifi_credentials[c].ssid));
    a.add(std::string(wifi_credentials[c].pass));
  }
  return true;
}

bool wcs_save() {
  WcsLock lock;

  JsonDocument json;
  JsonArray json_array = json.to<JsonArray>();
  wcs_to_json_array(json_array);

  if (json.overflowed()) {
    ESP_LOGE(TAG, "JSON document overflowed");
    return false;
  }

  std::string payload;
  serializeJson(json, payload);

  FILE *f = fopen(WCS_FILE, "w");
  if (f == nullptr) {
    ESP_LOGE(TAG, "fopen('%s', 'w') failed", WCS_FILE);
    return false;
  }

  const size_t written = fwrite(payload.data(), 1, payload.size(), f);
  fflush(f);
  fclose(f);

  if (written != payload.size()) {
    ESP_LOGE(TAG, "short write to %s (%u/%u bytes)", WCS_FILE,
             static_cast<unsigned>(written),
             static_cast<unsigned>(payload.size()));
    return false;
  }

  ESP_LOGI(TAG, "saved %u bytes to %s", static_cast<unsigned>(written),
           WCS_FILE);
  return true;
}

static void wcs_clear_all_creds() {
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    memset(ssids[c], 0, sizeof(ssids[c]));
    memset(passwords[c], 0, sizeof(passwords[c]));
  }
}

bool wcs_read_from_array(const JsonArray &wifi_creds) {
  WcsLock lock;
  wcs_clear_all_creds();

  if (wifi_creds.size() == 0) return true;

  uint8_t creds_idx = 0;
  for (JsonVariantConst creds : wifi_creds) {
    if (creds_idx >= MAX_WIFI_CREDENTIALS) break;
    if (creds.isNull() || creds.size() != 2) continue;

    const char *ssid = creds[0].as<const char *>();
    const char *pass = creds[1].as<const char *>();
    if (ssid == nullptr || ssid[0] == '\0') continue;
    if (pass == nullptr) pass = "";

    ESP_LOGI(TAG, "loaded ssid='%s'", ssid);
    str_n_copy_with_termination(ssids[creds_idx], ssid, sizeof(ssids[creds_idx]));
    str_n_copy_with_termination(passwords[creds_idx], pass,
                                sizeof(passwords[creds_idx]));
    ++creds_idx;
  }

  return true;
}

bool wcs_read() {
  WcsLock lock;

  FILE *f = fopen(WCS_FILE, "r");
  if (f == nullptr) {
    ESP_LOGI(TAG, "no credentials file yet (%s)", WCS_FILE);
    return false;
  }

  fseek(f, 0, SEEK_END);
  const long file_size = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (file_size <= 0 || file_size > 2048) {
    fclose(f);
    return false;
  }

  std::string payload(static_cast<size_t>(file_size), '\0');
  const size_t nread = fread(&payload[0], 1, payload.size(), f);
  fclose(f);
  if (nread != payload.size()) {
    ESP_LOGE(TAG, "short read from %s", WCS_FILE);
    return false;
  }

  JsonDocument json;
  const auto deserialize_error = deserializeJson(json, payload);
  if (deserialize_error) {
    ESP_LOGE(TAG, "deserializeJson failed: %s", deserialize_error.c_str());
    return false;
  }

  return wcs_read_from_array(json.as<JsonArray>());
}

static bool wcs_creds_already_stored(const char *ssid, const char *pass) {
  WcsLock lock;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    if (ssids[c][0] == '\0') continue;
    if (strcmp(ssids[c], ssid) == 0 && strcmp(passwords[c], pass) == 0) {
      return true;
    }
  }
  return false;
}

static void wcs_add_credentials(const char *ssid, const char *pass) {
  if (ssid == nullptr || ssid[0] == '\0') return;
  WcsLock lock;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    if (ssids[c][0] != '\0') continue;
    str_n_copy_with_termination(ssids[c], ssid, sizeof(ssids[c]));
    str_n_copy_with_termination(passwords[c], pass, sizeof(passwords[c]));
    return;
  }
}

void wcs_init() {
  wcs_ensure_mutex();
  wcs_read();

  // Import existing ESP-IDF NVS STA config if present and not yet stored
  wifi_config_t conf = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK) {
    char ssid_buf[MAX_WIFI_SSID_LEN + 1] = {};
    char pass_buf[MAX_WIFI_PASS_LEN + 1] = {};
    memcpy(ssid_buf, conf.sta.ssid,
           strnlen(reinterpret_cast<const char *>(conf.sta.ssid),
                   sizeof(conf.sta.ssid)));
    memcpy(pass_buf, conf.sta.password,
           strnlen(reinterpret_cast<const char *>(conf.sta.password),
                   sizeof(conf.sta.password)));

    if (ssid_buf[0] != '\0' &&
        wcs_stored_credentials_count() < MAX_WIFI_CREDENTIALS &&
        !wcs_creds_already_stored(ssid_buf, pass_buf)) {
      ESP_LOGI(TAG, "importing existing STA credential '%s'", ssid_buf);
      wcs_add_credentials(ssid_buf, pass_buf);
      wcs_save();
    }
  }

  ESP_LOGI(TAG, "found %u stored credentials",
           static_cast<unsigned>(wcs_stored_credentials_count()));
}

uint8_t wcs_stored_credentials_count() {
  WcsLock lock;
  uint8_t stored_cnt = 0;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    if (ssids[c][0] != '\0') ++stored_cnt;
  }
  return stored_cnt;
}

bool wcs_get_credential(uint8_t idx, char *ssid_out, size_t ssid_len,
                        char *pass_out, size_t pass_len) {
  WcsLock lock;
  uint8_t found = 0;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    if (ssids[c][0] == '\0') continue;
    if (found == idx) {
      str_n_copy_with_termination(ssid_out, ssids[c], ssid_len);
      str_n_copy_with_termination(pass_out, passwords[c], pass_len);
      return true;
    }
    ++found;
  }
  return false;
}
