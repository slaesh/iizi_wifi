#define __CUSTOM_PARAM_STORAGE_C__

#include "custom_param_storage.h"

#include <LittleFS.h>
#include <string.h>

#include "FS.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define FileFS   LittleFS
#define CPS_FILE F("/__iizi.cps")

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

static t_iizi_app_parameter *user_parameters = NULL;
static uint16_t n_custom_params              = 0;

uint16_t cps_custom_parameter_count() { return n_custom_params; }

void cps_init(t_iizi_app_parameter *params, const uint16_t n_params,
              boolean read_config) {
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

uint32_t cps_calculate_key_value_json_array_size(
    // needed for deserialization and owned string copies
    boolean including_memory_for_values) {
  CpsLock lock;
  if (user_parameters == NULL || n_custom_params == 0) return 0;

  const auto base_size =
      // parent array
      JSON_ARRAY_SIZE(n_custom_params) +
      // nested arrays (key, value)
      JSON_ARRAY_SIZE(2) * n_custom_params;

  if (!including_memory_for_values) {
    return base_size;
  }

  uint32_t mem_for_key_and_values = 0;
  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto &p = user_parameters[i];
    mem_for_key_and_values += (p.key ? strlen(p.key) : 0) + 1;
    mem_for_key_and_values += static_cast<uint32_t>(p.max_length) + 1;
    mem_for_key_and_values += 16;
  }

  return base_size + mem_for_key_and_values;
}

uint32_t cps_calculate_full_json_array_size() {
  CpsLock lock;
  if (user_parameters == NULL || n_custom_params == 0) return 0;

  uint32_t value_mem = 0;
  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto &p = user_parameters[i];
    value_mem += static_cast<uint32_t>(p.max_length) + 1 + 16;
  }

  return
      // parent array
      JSON_ARRAY_SIZE(n_custom_params) +
      // nested arrays (key, value, type, max_length, label)
      JSON_ARRAY_SIZE(5) * n_custom_params +
      // max_len + owned copies of mutable value strings
      n_custom_params * sizeof(uint16_t) + value_mem;
}

boolean cps_to_json_array(const JsonArray &json_array) {
  CpsLock lock;
  // nothing to do
  if (user_parameters == NULL || n_custom_params == 0) return true;

  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto p = user_parameters[i];
    const auto a = json_array.createNestedArray();
    // order of entries needs to be [key, val, type, max_length, label]
    a.add(p.key ? p.key : "");
    // copy mutable value so JsonDocument owns a snapshot after lock release
    a.add(String(p.value ? p.value : ""));
    a.add(p.type ? p.type : "str");
    a.add(p.max_length);
    a.add(p.label ? p.label : "");
  }

  return true;
}

boolean cps_save() {
  CpsLock lock;
  if (user_parameters == NULL || n_custom_params == 0) return true;

  const auto json_doc_size = cps_calculate_key_value_json_array_size(true);

  DynamicJsonDocument json(json_doc_size);
  const auto params_array = json.to<JsonArray>();

  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto p = user_parameters[i];
    if (p.key == NULL) continue;
    const auto a = params_array.createNestedArray();
    a.add(p.key);
    a.add(String(p.value ? p.value : ""));
  }

  if (json.overflowed()) {
    Serial.println("cps_save(): JSON document overflowed!");
    return false;
  }

  File f = FileFS.open(CPS_FILE, "w", true);
  if (!f) {
    Serial.println("cps_save(): FAILED to open file for writing!");
    return false;
  }

  const auto n_bytes_written = serializeJson(json, f);

  f.flush();
  f.close();

  if (n_bytes_written == 0) {
    Serial.println(
        "cps_save(): FAILED to write any bytes (JSON too large or disk full)");
    return false;
  }

  Serial.printf("cps_save(): %u bytes written successfully\n",
                static_cast<unsigned>(n_bytes_written));

  return true;
}

boolean cps_read_from_array(const JsonArray &custom_params_key_values) {
  CpsLock lock;
  if (user_parameters == NULL || n_custom_params == 0) return true;
  if (custom_params_key_values.size() == 0) return true;

  for (auto key_value : custom_params_key_values) {
    if (key_value.size() != 2) continue;

    const char *key = key_value[0].as<const char *>();
    const char *val = key_value[1].as<const char *>();
    if (key == NULL) continue;
    if (val == NULL) val = "";

    for (uint16_t i = 0; i < n_custom_params; ++i) {
      const auto p = user_parameters + i;
      if (p->key == NULL || p->value == NULL) continue;
      if (strcmp(key, p->key) != 0) continue;

      char *cur_val = const_cast<char *>(p->value);
      strncpy(cur_val, val, p->max_length);
      cur_val[p->max_length] = '\0';
    }
  }

  return true;
}

boolean cps_read() {
  CpsLock lock;
  if (user_parameters == NULL || n_custom_params == 0) return false;

  File f = FileFS.open(CPS_FILE, "r");
  if (!f) {
    Serial.println("cps_read(): cant open file??");
    return false;
  }

  const auto json_doc_size = cps_calculate_key_value_json_array_size(true);

  DynamicJsonDocument json(json_doc_size);

  const auto deserialize_error = deserializeJson(json, f);
  f.close();

  if (deserialize_error) {
    Serial.print(F("cps_read(): deserializeJson() failed with code "));
    Serial.println(deserialize_error.f_str());

    return false;
  }

  const auto custom_params_key_values = json.as<JsonArray>();
  return cps_read_from_array(custom_params_key_values);
}

const char *iizi_get_parameter_value(const char *param_key) {
  if (param_key == NULL) return NULL;
  CpsLock lock;

  for (uint16_t i = 0; i < n_custom_params; ++i) {
    const auto p = user_parameters + i;
    if (p->key == NULL) continue;
    if (strcmp(param_key, p->key) != 0) continue;

    return p->value;
  }

  return NULL;
}
