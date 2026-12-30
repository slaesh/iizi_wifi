#define __WIFI_CREDENTIAL_STORAGE_C__

#include "wifi_credential_storage.h"

#include <LittleFS.h>
#include <WiFi.h>
#include <string.h>

#include "FS.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define FileFS   LittleFS
#define WCS_FILE F("/__iizi.wifi")

static SemaphoreHandle_t wcs_mutex = nullptr;
static portMUX_TYPE wcs_init_mux   = portMUX_INITIALIZER_UNLOCKED;

static void wcs_ensure_mutex() {
  if (wcs_mutex == nullptr) {
    SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
    portENTER_CRITICAL(&wcs_init_mux);
    if (wcs_mutex == nullptr) {
      wcs_mutex = m;
      m         = nullptr;
    }
    portEXIT_CRITICAL(&wcs_init_mux);
    if (m != nullptr) {
      vSemaphoreDelete(m);
    }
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
static char passswords[MAX_WIFI_CREDENTIALS][MAX_WIFI_PASS_LEN + 1];

t_wifi_credentials wifi_credentials[MAX_WIFI_CREDENTIALS] = {
    {
        .ssid = ssids[0],
        .pass = passswords[0],
    },
    {
        .ssid = ssids[1],
        .pass = passswords[1],
    },
    {
        .ssid = ssids[2],
        .pass = passswords[2],
    },
    {
        .ssid = ssids[3],
        .pass = passswords[3],
    },
};

uint32_t wcs_calculate_json_array_size(
    // needed for deserialization and owned string copies
    boolean including_memory_for_values) {
  const auto n_wifi_creds = MAX_WIFI_CREDENTIALS;

  const auto base_size =
      // parent array
      JSON_ARRAY_SIZE(n_wifi_creds) +
      // nested arrays (ssid, pass)
      JSON_ARRAY_SIZE(2) * n_wifi_creds;

  if (!including_memory_for_values) {
    return base_size;
  }

  const auto mem_for_key_and_values =
      n_wifi_creds * (MAX_WIFI_SSID_LEN + 1 + MAX_WIFI_PASS_LEN + 1 + 16);

  return base_size + mem_for_key_and_values;
}

boolean wcs_to_json_array(const JsonArray &json_array) {
  WcsLock lock;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    const auto creds = wifi_credentials[c];

    if (creds.ssid[0] == 0) continue;

    const auto a = json_array.createNestedArray();

    // order of entries needs to be [ssid, pass]
    // copy via String so the JsonDocument owns the strings after lock release
    a.add(String(creds.ssid));
    a.add(String(creds.pass));
  }

  return true;
}

boolean wcs_save() {
  WcsLock lock;
  const auto json_size = wcs_calculate_json_array_size(true);

  DynamicJsonDocument json(json_size);
  const auto json_array = json.to<JsonArray>();

  wcs_to_json_array(json_array);

  if (json.overflowed()) {
    Serial.println("wcs_save(): JSON document overflowed!");
    return false;
  }

  File f = FileFS.open(WCS_FILE, "w", true);
  if (!f) {
    Serial.println("wcs_save(): cant open file??");
    return false;
  }

  const auto n_bytes_written = serializeJson(json, f);

  f.flush();
  f.close();

  if (n_bytes_written == 0) {
    Serial.println("wcs_save(): failed to write bytes!");
    return false;
  }

  Serial.printf("wcs_save(): %u bytes written\n",
                static_cast<unsigned>(n_bytes_written));

  return true;
}

void str_n_copy_with_termination(char *dst, const char *src, size_t len) {
  if (dst == nullptr || len == 0) return;
  if (src == nullptr) {
    dst[0] = '\0';
    return;
  }
  strncpy(dst, src, len - 1);
  dst[len - 1] = '\0';
}

void wcs_clear_all_creds() {
  WcsLock lock;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    const auto creds = wifi_credentials[c];

    memset((void *)creds.ssid, 0, MAX_WIFI_SSID_LEN + 1);
    memset((void *)creds.pass, 0, MAX_WIFI_PASS_LEN + 1);
  }
}

boolean wcs_read_from_array(const JsonArray &wifi_creds) {
  WcsLock lock;
  wcs_clear_all_creds();

  if (wifi_creds.size() == 0) return true;

  uint8_t creds_idx = 0;

  for (auto creds : wifi_creds) {
    if (creds_idx >= MAX_WIFI_CREDENTIALS) break;
    if (creds.isNull() || creds.size() != 2) continue;

    const auto ssid = creds[0].as<String>();
    const auto pass = creds[1].as<String>();
    if (ssid.isEmpty()) continue;

    Serial.printf("wcs_read_from_array(): ssid='%s'\n", ssid.c_str());

    const auto c = wifi_credentials + creds_idx;

    char *cur_ssid = (char *)(c->ssid);
    str_n_copy_with_termination(cur_ssid, ssid.c_str(), MAX_WIFI_SSID_LEN + 1);

    char *cur_pass = (char *)(c->pass);
    str_n_copy_with_termination(cur_pass, pass.c_str(), MAX_WIFI_PASS_LEN + 1);

    ++creds_idx;
  }

  return true;
}

boolean wcs_read() {
  WcsLock lock;
  File f = FileFS.open(WCS_FILE, "r");
  if (!f) {
    Serial.println("wcs_read(): cant open file??");
    return false;
  }

  const auto json_doc_size = wcs_calculate_json_array_size(true);

  DynamicJsonDocument json(json_doc_size);

  const auto deserialize_error = deserializeJson(json, f);
  f.close();

  if (deserialize_error) {
    Serial.print(F("wcs_read(): deserializeJson() failed with code "));
    Serial.println(deserialize_error.f_str());

    return false;
  }

  const auto wifi_creds = json.as<JsonArray>();
  return wcs_read_from_array(wifi_creds);
}

static String bounded_to_string(const uint8_t *buf, size_t max_len) {
  const size_t len = strnlen(reinterpret_cast<const char *>(buf), max_len);
  String out;
  out.reserve(len);
  for (size_t i = 0; i < len; ++i) {
    out += static_cast<char>(buf[i]);
  }
  return out;
}

// WiFi.begin() has to be called before that this may work..
String getStoredWiFiSSID() {
  if (WiFi.getMode() == WIFI_MODE_NULL) {
    return String();
  }

  wifi_ap_record_t info = {};
  if (esp_wifi_sta_get_ap_info(&info) == ESP_OK) {
    return bounded_to_string(info.ssid, sizeof(info.ssid));
  }

  wifi_config_t conf = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK) {
    return String();
  }

  return bounded_to_string(conf.sta.ssid, sizeof(conf.sta.ssid));
}

// WiFi.begin() has to be called before that this may work..
String getStoredWiFiPass() {
  if (WiFi.getMode() == WIFI_MODE_NULL) {
    return String();
  }

  wifi_config_t conf = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK) {
    return String();
  }

  return bounded_to_string(conf.sta.password, sizeof(conf.sta.password));
}

bool wcs_creds_already_stored(String ssid, String pass) {
  WcsLock lock;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    const auto creds = wifi_credentials + c;
    if (creds->ssid[0] == 0) continue;

    if (ssid == creds->ssid && pass == creds->pass) return true;
  }

  return false;
}

void wcs_add_credentials(String ssid, String pass) {
  if (ssid.isEmpty()) return;
  WcsLock lock;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    const auto creds = wifi_credentials + c;

    // already something stored?
    if (creds->ssid[0] != 0) continue;

    char *cur_ssid = (char *)(creds->ssid);
    str_n_copy_with_termination(cur_ssid, ssid.c_str(), MAX_WIFI_SSID_LEN + 1);

    char *cur_pass = (char *)(creds->pass);
    str_n_copy_with_termination(cur_pass, pass.c_str(), MAX_WIFI_PASS_LEN + 1);

    // we did it, done here!
    return;
  }
}

void wcs_init() {
  wcs_ensure_mutex();
  const bool has_wcs_file = FileFS.exists(WCS_FILE);
  if (has_wcs_file) {
    wcs_read();
  }

  const auto n_creds_stored = wcs_stored_credentials_count();
  Serial.printf("wcs_init(): found %d stored credentials\n", n_creds_stored);

  // Only import legacy ESP-stored credentials on first run when no WCS file
  // exists yet, so user-deleted credentials are not resurrected on reboot.
  if (has_wcs_file) return;

  const auto ssid = getStoredWiFiSSID();
  const auto pass = getStoredWiFiPass();

  Serial.printf("wcs_init(): ESP stored ssid='%s'\n", ssid.c_str());

  if (ssid.isEmpty()) return;
  if (n_creds_stored >= MAX_WIFI_CREDENTIALS) return;
  if (wcs_creds_already_stored(ssid, pass)) return;

  Serial.println("wcs_init(): adding last known ESP credentials");

  wcs_add_credentials(ssid, pass);
  wcs_save();
}

uint8_t wcs_stored_credentials_count() {
  WcsLock lock;
  uint8_t stored_cnt = 0;

  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    const auto creds = wifi_credentials[c];

    if (creds.ssid[0] == 0) continue;

    ++stored_cnt;
  }

  return stored_cnt;
}

bool wcs_get_credential(uint8_t idx, char *ssid_out, size_t ssid_len,
                        char *pass_out, size_t pass_len) {
  WcsLock lock;
  uint8_t found = 0;
  for (uint8_t c = 0; c < MAX_WIFI_CREDENTIALS; ++c) {
    if (wifi_credentials[c].ssid[0] == 0) continue;
    if (found == idx) {
      str_n_copy_with_termination(ssid_out, wifi_credentials[c].ssid, ssid_len);
      str_n_copy_with_termination(pass_out, wifi_credentials[c].pass, pass_len);
      return true;
    }
    ++found;
  }
  return false;
}
