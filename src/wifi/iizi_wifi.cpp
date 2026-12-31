#include "iizi_wifi.h"

#include <atomic>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <stdio.h>
#include <string.h>

#include "../storage/wifi_credential_storage.h"
#include "../task/iizi_task.h"

static const char *TAG = "iizi_wifi";

static std::atomic<bool> s_wifi_connected{false};
static std::atomic<bool> s_wifi_scanning{false};
static std::atomic<bool> s_wifi_initialized{false};
static std::atomic<bool> s_force_reconnect_now{false};
static std::atomic<uint32_t> s_ip_addr{0};

static SemaphoreHandle_t s_scan_mutex = nullptr;
static portMUX_TYPE s_scan_init_mux   = portMUX_INITIALIZER_UNLOCKED;
static std::vector<t_iizi_scanned_net> s_scan_cache;

static void ensure_scan_mutex() {
  if (s_scan_mutex == nullptr) {
    SemaphoreHandle_t m = xSemaphoreCreateMutex();
    portENTER_CRITICAL(&s_scan_init_mux);
    if (s_scan_mutex == nullptr) {
      s_scan_mutex = m;
      m            = nullptr;
    }
    portEXIT_CRITICAL(&s_scan_init_mux);
    if (m != nullptr) {
      vSemaphoreDelete(m);
    }
  }
}

static void cache_scan_results() {
  ensure_scan_mutex();
  uint16_t ap_count = 0;
  if (esp_wifi_scan_get_ap_num(&ap_count) != ESP_OK) {
    return;
  }

  std::vector<t_iizi_scanned_net> unique_nets;
  if (ap_count > 0) {
    std::vector<wifi_ap_record_t> records(ap_count);
    if (esp_wifi_scan_get_ap_records(&ap_count, records.data()) == ESP_OK) {
      unique_nets.reserve(ap_count);
      for (uint16_t i = 0; i < ap_count; ++i) {
        const char *raw_ssid = reinterpret_cast<const char *>(records[i].ssid);
        const size_t slen    = strnlen(raw_ssid, sizeof(records[i].ssid));
        if (slen == 0) continue;
        std::string ssid(raw_ssid, slen);
        const int8_t rssi = records[i].rssi;

        bool merged = false;
        for (auto &existing : unique_nets) {
          if (existing.ssid == ssid) {
            if (rssi > existing.rssi) existing.rssi = rssi;
            merged = true;
            break;
          }
        }
        if (!merged) {
          unique_nets.push_back({std::move(ssid), rssi});
        }
      }
    }
  }

  if (s_scan_mutex != nullptr) {
    xSemaphoreTake(s_scan_mutex, portMAX_DELAY);
    s_scan_cache = std::move(unique_nets);
    xSemaphoreGive(s_scan_mutex);
  }
}

static uint32_t now_ms() {
  return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

static void wifi_event_handler(void * /*arg*/, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
  if (event_base == WIFI_EVENT) {
    switch (event_id) {
      case WIFI_EVENT_STA_START:
        ESP_LOGI(TAG, "STA started");
        if (wcs_stored_credentials_count() > 0) {
          esp_wifi_connect();
        }
        break;
      case WIFI_EVENT_STA_DISCONNECTED: {
        s_wifi_connected.store(false, std::memory_order_release);
        s_ip_addr.store(0, std::memory_order_release);
        const auto *disc =
            static_cast<const wifi_event_sta_disconnected_t *>(event_data);
        ESP_LOGW(TAG, "STA disconnected (reason=%d)", disc ? disc->reason : -1);
        break;
      }
      case WIFI_EVENT_SCAN_DONE:
        cache_scan_results();
        s_wifi_scanning.store(false, std::memory_order_release);
        ESP_LOGI(TAG, "WiFi scan done");
        break;
      default:
        break;
    }
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    const auto *event = static_cast<const ip_event_got_ip_t *>(event_data);
    s_ip_addr.store(event ? event->ip_info.ip.addr : 0,
                    std::memory_order_release);
    s_wifi_connected.store(true, std::memory_order_release);
    ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_LOST_IP) {
    s_ip_addr.store(0, std::memory_order_release);
    s_wifi_connected.store(false, std::memory_order_release);
    ESP_LOGW(TAG, "STA lost IP");
  }
}

void iizi_wifi_init() {
  if (s_wifi_initialized.exchange(true, std::memory_order_acq_rel)) return;

  esp_err_t err = esp_netif_init();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    ESP_LOGE(TAG, "esp_netif_init failed: %s", esp_err_to_name(err));
  }

  err = esp_event_loop_create_default();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    ESP_LOGE(TAG, "esp_event_loop_create_default failed: %s",
             esp_err_to_name(err));
  }

  esp_netif_create_default_wifi_sta();
  esp_netif_create_default_wifi_ap();

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));

  ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                             &wifi_event_handler, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                             &wifi_event_handler, nullptr));
  ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP,
                                             &wifi_event_handler, nullptr));

  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
}

void iizi_wifi_disable_driver_nvs() {
  // Keep WiFi driver config in RAM so periodic credential rotation does not
  // wear out NVS flash; iizi_wifi manages persistence in its own NVS key.
  esp_err_t err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "esp_wifi_set_storage(RAM) failed: %s", esp_err_to_name(err));
  }
}

void iizi_wifi_start_sta() { ESP_ERROR_CHECK(esp_wifi_start()); }

bool iizi_wifi_is_connected() {
  return s_wifi_connected.load(std::memory_order_acquire);
}

bool iizi_wifi_get_ip_str(char *out, size_t len) {
  if (out == nullptr || len == 0) return false;
  esp_ip4_addr_t ip = {.addr = s_ip_addr.load(std::memory_order_acquire)};
  snprintf(out, len, IPSTR, IP2STR(&ip));
  return s_wifi_connected.load(std::memory_order_acquire);
}

bool iizi_wifi_get_ssid(char *out, size_t len) {
  if (out == nullptr || len == 0) return false;
  out[0] = '\0';
  if (!iizi_wifi_is_connected()) return false;

  wifi_ap_record_t info = {};
  if (esp_wifi_sta_get_ap_info(&info) != ESP_OK) return false;

  const size_t n =
      strnlen(reinterpret_cast<const char *>(info.ssid), sizeof(info.ssid));
  const size_t copy_len = n < (len - 1) ? n : (len - 1);
  memcpy(out, info.ssid, copy_len);
  out[copy_len] = '\0';
  return true;
}

int8_t iizi_wifi_get_rssi() {
  wifi_ap_record_t info = {};
  if (esp_wifi_sta_get_ap_info(&info) != ESP_OK) return 0;
  return info.rssi;
}

bool iizi_wifi_is_scanning() {
  return s_wifi_scanning.load(std::memory_order_acquire) ||
         iizi_task_is_wifi_scan_requested();
}

void iizi_wifi_get_scan_results(std::vector<t_iizi_scanned_net> &out) {
  ensure_scan_mutex();
  out.clear();
  if (s_scan_mutex != nullptr) {
    xSemaphoreTake(s_scan_mutex, portMAX_DELAY);
    out = s_scan_cache;
    xSemaphoreGive(s_scan_mutex);
  }
}

void iizi_wifi_trigger_reconnect() {
  s_force_reconnect_now.store(true, std::memory_order_release);
}

void iizi_wifi_start_a_scan() {
  if (s_wifi_scanning.load(std::memory_order_acquire)) return;

  // Avoid ESP_ERR_WIFI_STATE when STA is stuck mid-connect
  if (!iizi_wifi_is_connected()) {
    esp_wifi_disconnect();
  }

  wifi_scan_config_t scan_cfg   = {};
  scan_cfg.show_hidden          = true;
  scan_cfg.scan_type            = WIFI_SCAN_TYPE_ACTIVE;
  scan_cfg.scan_time.active.min = 100;
  scan_cfg.scan_time.active.max = 300;

  s_wifi_scanning.store(true, std::memory_order_release);
  const esp_err_t err = esp_wifi_scan_start(&scan_cfg, false);
  if (err != ESP_OK) {
    s_wifi_scanning.store(false, std::memory_order_release);
    ESP_LOGE(TAG, "esp_wifi_scan_start failed: %s", esp_err_to_name(err));
    return;
  }
  ESP_LOGI(TAG, "WiFi scan started");
}

static void connect_to_credential(const char *ssid, const char *pass) {
  wifi_config_t sta_cfg = {};
  const size_t ssid_len = strnlen(ssid, sizeof(sta_cfg.sta.ssid));
  const size_t pass_len = strnlen(pass, sizeof(sta_cfg.sta.password));
  // ESP-IDF ssid (32B) and password (64B) are NOT required to be NUL-terminated
  // when at maximum length.
  memcpy(sta_cfg.sta.ssid, ssid, ssid_len);
  memcpy(sta_cfg.sta.password, pass, pass_len);

  esp_wifi_disconnect();
  vTaskDelay(pdMS_TO_TICKS(100));
  esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &sta_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_set_config(STA) failed: %s", esp_err_to_name(err));
  }
  err = esp_wifi_connect();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_connect failed: %s", esp_err_to_name(err));
  }
}

void iizi_wifi_loop() {
  constexpr uint32_t CHECK_WIFI_INTERVAL            = 2000;
  constexpr uint32_t WIFI_RECONNECT_THRESHOLD       = 20000;
  constexpr uint32_t WIFI_RECONNECT_WAITING_TIMEOUT = 15000;
  constexpr uint32_t WIFI_PORTAL_OPEN_AFTER_RETRIES = 4;

  static uint32_t reconnect_count  = 0;
  static uint32_t disconnect_count = 0;
  static uint8_t wifi_cred_idx     = 0;
  static uint32_t last_check_ms    = 0;
  static uint32_t last_attempt_ms  = 0;
  static bool attempted_once       = false;

  const uint32_t now = now_ms();

  bool force_now = s_force_reconnect_now.exchange(false, std::memory_order_acq_rel);
  if (force_now) {
    wifi_cred_idx    = 0;
    reconnect_count  = 0;
    disconnect_count = WIFI_RECONNECT_THRESHOLD / CHECK_WIFI_INTERVAL;
    last_check_ms    = 0;
    attempted_once   = false;
    s_wifi_connected.store(false, std::memory_order_release);
    s_ip_addr.store(0, std::memory_order_release);
    esp_wifi_disconnect();
  }

  if (last_check_ms != 0 && (now - last_check_ms) < CHECK_WIFI_INTERVAL) {
    return;
  }
  last_check_ms = now;

  if (!force_now && iizi_wifi_is_connected()) {
    disconnect_count = 0;
    reconnect_count  = 0;
    return;
  }

  if (disconnect_count < WIFI_RECONNECT_THRESHOLD / CHECK_WIFI_INTERVAL) {
    ++disconnect_count;
    return;
  }

  const uint8_t n_wifi_creds = wcs_stored_credentials_count();
  if (n_wifi_creds == 0) {
    wifi_mode_t mode = WIFI_MODE_NULL;
    esp_wifi_get_mode(&mode);
    if (mode != WIFI_MODE_AP && mode != WIFI_MODE_APSTA) {
      iizi_task_request_portal_open();
    }
    return;
  }

  if (iizi_wifi_is_scanning()) {
    return;
  }

  if (attempted_once && (now - last_attempt_ms) < WIFI_RECONNECT_WAITING_TIMEOUT) {
    return;
  }

  wifi_cred_idx %= n_wifi_creds;

  char ssid_buf[MAX_WIFI_SSID_LEN + 1] = {};
  char pass_buf[MAX_WIFI_PASS_LEN + 1] = {};
  if (!wcs_get_credential(wifi_cred_idx, ssid_buf, sizeof(ssid_buf), pass_buf,
                          sizeof(pass_buf)) ||
      ssid_buf[0] == '\0') {
    wifi_cred_idx = 0;
    return;
  }

  ESP_LOGI(TAG, "connecting to (%u) '%s'", wifi_cred_idx, ssid_buf);
  connect_to_credential(ssid_buf, pass_buf);

  last_attempt_ms = now;
  attempted_once  = true;

  wifi_cred_idx = (wifi_cred_idx + 1) % n_wifi_creds;

  wifi_mode_t mode = WIFI_MODE_NULL;
  esp_wifi_get_mode(&mode);
  if (wifi_cred_idx == 0 && !iizi_wifi_is_connected() &&
      mode != WIFI_MODE_AP && mode != WIFI_MODE_APSTA &&
      reconnect_count >= WIFI_PORTAL_OPEN_AFTER_RETRIES) {
    ESP_LOGI(TAG, "opening AP after failed reconnect attempts");
    iizi_task_request_portal_open();
  }

  ++reconnect_count;
}
