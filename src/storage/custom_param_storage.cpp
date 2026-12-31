#include "custom_param_storage.h"

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdio.h>
#include <string.h>
#include <string>

static const char *TAG = "iizi_cps";

#ifndef IIZI_LITTLEFS_BASE_PATH
#define IIZI_LITTLEFS_BASE_PATH "/littlefs"
#endif

static const char *CPS_FILE = IIZI_LITTLEFS_BASE_PATH "/__iizi.cps";

static SemaphoreHandle_t cps_mutex = nullptr;

static void cps_ensure_mutex() {
  if (cps_mutex == nullptr) {
    cps_mutex = xSemaphoreCreateRecursiveMutex();
  }
}

struct CpsLock {
  CpsLock() {
    cps_ensure_mutex();
    if (cps_mutex != nullptr) {
      xSemaphoreTakeRecursive(cps_mutex, portMAX_DELAY);
    }
  }
  ~CpsLock() {
    if (cps_mutex != nullptr) {
      xSemaphoreGiveRecursive(cps_mutex);
    }
  }
};

static t_iizi_app_parameter *user_parameters = nullptr;
static uint16_t n_custom_params              = 0;

uint16_t cps_custom_parameter_count() { return n_custom_params; }

void cps_init(t_iizi_app_parameter *params, const uint16_t n_params,
              bool read_config) {
  cps_ensure_mutex();
  {
    CpsLock lock;
    user_parameters = params;
    n_custom_params = params ? n_params : 0;
  }

  if (read_config) {
    cps_read();
  }
}

bool cps_to_json_array(JsonArray json_array) {
  CpsLock lock;
  if (user_parameters == nullptr || n_custom_params == 0) return true;

  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto p = user_parameters[i];
    JsonArray a  = json_array.add<JsonArray>();
    // order of entries needs to be [key, val, type, max_length, label]
    a.add(p.key ? p.key : "");
    a.add(std::string(p.value ? p.value : ""));
    a.add(p.type ? p.type : "str");
    a.add(p.max_length);
    a.add(p.label ? p.label : "");
  }

  return true;
}

bool cps_save() {
  CpsLock lock;
  if (user_parameters == nullptr || n_custom_params == 0) return true;

  JsonDocument json;
  JsonArray params_array = json.to<JsonArray>();

  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto p = user_parameters[i];
    if (p.key == nullptr) continue;
    JsonArray a = params_array.add<JsonArray>();
    a.add(p.key);
    a.add(std::string(p.value ? p.value : ""));
  }

  if (json.overflowed()) {
    ESP_LOGE(TAG, "JSON document overflowed");
    return false;
  }

  std::string payload;
  serializeJson(json, payload);

  FILE *f = fopen(CPS_FILE, "w");
  if (f == nullptr) {
    ESP_LOGE(TAG, "fopen('%s', 'w') failed", CPS_FILE);
    return false;
  }

  const size_t written = fwrite(payload.data(), 1, payload.size(), f);
  fflush(f);
  fclose(f);

  if (written != payload.size()) {
    ESP_LOGE(TAG, "short write to %s (%u/%u bytes)", CPS_FILE,
             static_cast<unsigned>(written),
             static_cast<unsigned>(payload.size()));
    return false;
  }

  ESP_LOGI(TAG, "saved %u bytes to %s", static_cast<unsigned>(written),
           CPS_FILE);
  return true;
}

bool cps_read_from_array(const JsonArray &custom_params_key_values) {
  CpsLock lock;
  if (user_parameters == nullptr || n_custom_params == 0) return true;
  if (custom_params_key_values.size() == 0) return true;

  for (JsonVariantConst key_value : custom_params_key_values) {
    if (key_value.size() != 2) continue;

    const char *key = key_value[0].as<const char *>();
    const char *val = key_value[1].as<const char *>();
    if (key == nullptr) continue;
    if (val == nullptr) val = "";

    for (uint16_t i = 0; i < n_custom_params; ++i) {
      const auto p = user_parameters + i;
      if (p->key == nullptr || p->value == nullptr) continue;
      if (strcmp(key, p->key) != 0) continue;

      char *cur_val = const_cast<char *>(p->value);
      strncpy(cur_val, val, p->max_length);
      cur_val[p->max_length] = '\0';
    }
  }

  return true;
}

bool cps_read() {
  CpsLock lock;
  if (user_parameters == nullptr || n_custom_params == 0) return false;

  FILE *f = fopen(CPS_FILE, "r");
  if (f == nullptr) {
    return false;
  }

  fseek(f, 0, SEEK_END);
  const long file_size = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (file_size <= 0 || file_size > 8192) {
    fclose(f);
    return false;
  }

  std::string payload(static_cast<size_t>(file_size), '\0');
  const size_t nread = fread(&payload[0], 1, payload.size(), f);
  fclose(f);
  if (nread != payload.size()) {
    ESP_LOGE(TAG, "short read from %s", CPS_FILE);
    return false;
  }

  JsonDocument json;
  const auto deserialize_error = deserializeJson(json, payload);
  if (deserialize_error) {
    ESP_LOGE(TAG, "deserializeJson failed: %s", deserialize_error.c_str());
    return false;
  }

  return cps_read_from_array(json.as<JsonArray>());
}

const char *iizi_get_parameter_value(const char *param_key) {
  if (param_key == nullptr) return nullptr;
  CpsLock lock;

  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto p = user_parameters + i;
    if (p->key == nullptr) continue;
    if (strcmp(param_key, p->key) != 0) continue;
    return p->value;
  }

  return nullptr;
}
