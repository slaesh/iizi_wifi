#include "custom_param_storage.h"

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <nvs.h>
#include <string.h>
#include <string>

static const char *TAG     = "iizi_cps";
static const char *NVS_NS  = "iizi_cps";
static const char *NVS_KEY = "params";

static SemaphoreHandle_t cps_mutex = nullptr;
static portMUX_TYPE cps_init_mux   = portMUX_INITIALIZER_UNLOCKED;

static void cps_ensure_mutex() {
  if (cps_mutex == nullptr) {
    SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
    portENTER_CRITICAL(&cps_init_mux);
    if (cps_mutex == nullptr) {
      cps_mutex = m;
      m         = nullptr;
    }
    portEXIT_CRITICAL(&cps_init_mux);
    if (m != nullptr) {
      vSemaphoreDelete(m);
    }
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

  nvs_handle_t handle;
  esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
    return false;
  }

  err = nvs_set_blob(handle, NVS_KEY, payload.data(), payload.size());
  if (err == ESP_OK) {
    err = nvs_commit(handle);
  }
  nvs_close(handle);

  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs_set_blob/commit failed: %s", esp_err_to_name(err));
    return false;
  }

  ESP_LOGI(TAG, "saved %u bytes to NVS", static_cast<unsigned>(payload.size()));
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

  nvs_handle_t handle;
  esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &handle);
  if (err != ESP_OK) {
    return false;
  }

  size_t required = 0;
  bool is_blob    = true;
  err             = nvs_get_blob(handle, NVS_KEY, nullptr, &required);
  if (err == ESP_ERR_NVS_TYPE_MISMATCH) {
    is_blob = false;
    err     = nvs_get_str(handle, NVS_KEY, nullptr, &required);
  }
  if (err != ESP_OK || required == 0) {
    nvs_close(handle);
    return false;
  }

  std::string payload(required, '\0');
  err = is_blob ? nvs_get_blob(handle, NVS_KEY, &payload[0], &required)
                : nvs_get_str(handle, NVS_KEY, &payload[0], &required);
  nvs_close(handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "nvs read failed: %s", esp_err_to_name(err));
    return false;
  }
  if (!is_blob && required > 0 && payload[required - 1] == '\0') {
    payload.resize(required - 1);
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
