#include "iizi_ota.h"

#ifdef IIZI_ENABLE_OTA

#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>

#include <esp_flash.h>
#include <esp_http_client.h>
#include <esp_idf_version.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "../iizi_app_parameters.h"
#include "../portal/iizi_portal.h"
#include "../webserver/info_routes.h"
#include "../wifi/iizi_wifi.h"

static const char *TAG = "iizi_ota";

constexpr size_t OTA_READ_BUF_SIZE         = 2048;
constexpr uint32_t DEFAULT_INTERVAL_MS     = 30 * 60 * 1000;
constexpr uint32_t DEFAULT_INITIAL_DELAY_MS = 10 * 1000;
constexpr uint32_t EMPTY_HOST_BACKOFF_MS   = 2000;

static t_iizi_ota_config s_cfg = {};
static std::atomic<bool> s_initialized{false};
static std::atomic<bool> s_check_now{false};
static std::atomic<bool> s_in_progress{false};
static uint32_t s_last_check_ms = 0;

static uint32_t now_ms() {
  return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

static std::string trim_copy(const char *raw) {
  if (raw == nullptr) return "";
  std::string s(raw);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
    s.erase(s.begin());
  }
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
    s.pop_back();
  }
  return s;
}

static void format_mac(esp_mac_type_t type, char out[18]) {
  uint8_t raw[6] = {};
  esp_read_mac(raw, type);
  snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
           raw[0], raw[1], raw[2], raw[3], raw[4], raw[5]);
}

void iizi_ota_init(const t_iizi_ota_config *cfg) {
  if (cfg == nullptr || cfg->hw_handle == nullptr || cfg->hw_handle[0] == '\0') {
    ESP_LOGE(TAG, "iizi_ota_init: missing hw_handle");
    return;
  }

  s_cfg.hw_handle   = cfg->hw_handle;
  s_cfg.hw_revision = cfg->hw_revision ? cfg->hw_revision : 1;
  s_cfg.interval_ms = cfg->interval_ms ? cfg->interval_ms : DEFAULT_INTERVAL_MS;
  s_cfg.initial_delay_ms =
      cfg->initial_delay_ms ? cfg->initial_delay_ms : DEFAULT_INITIAL_DELAY_MS;
  s_cfg.host_param_key =
      cfg->host_param_key ? cfg->host_param_key : "ota_s";
  s_cfg.port_param_key =
      cfg->port_param_key ? cfg->port_param_key : "ota_p";
  s_cfg.path_param_key =
      cfg->path_param_key ? cfg->path_param_key : "ota_u";
  s_cfg.channel_param_key =
      cfg->channel_param_key ? cfg->channel_param_key : "ota_c";
  s_cfg.friendly_param_key =
      cfg->friendly_param_key ? cfg->friendly_param_key : "frnd_n";

  const uint32_t now = now_ms();
  const uint32_t offset =
      s_cfg.interval_ms > s_cfg.initial_delay_ms
          ? (s_cfg.interval_ms - s_cfg.initial_delay_ms)
          : 0;
  s_last_check_ms = now - offset;
  s_check_now.store(false, std::memory_order_release);
  s_initialized.store(true, std::memory_order_release);

  ESP_LOGI(TAG, "OTA enabled: hw=%s rev=%u interval=%lus", s_cfg.hw_handle,
           static_cast<unsigned>(s_cfg.hw_revision),
           static_cast<unsigned long>(s_cfg.interval_ms / 1000));
}

void iizi_ota_init_simple(const char *hw_handle, uint16_t hw_revision,
                          uint32_t interval_ms) {
  t_iizi_ota_config cfg = {};
  cfg.hw_handle         = hw_handle;
  cfg.hw_revision       = hw_revision;
  cfg.interval_ms       = interval_ms;
  iizi_ota_init(&cfg);
}

void iizi_ota_trigger_check() {
  s_check_now.store(true, std::memory_order_release);
}

bool iizi_ota_in_progress() {
  return s_in_progress.load(std::memory_order_acquire);
}

static bool perform_http_ota(const std::string &url) {
  const esp_partition_t *update_partition =
      esp_ota_get_next_update_partition(nullptr);
  if (update_partition == nullptr) {
    ESP_LOGE(TAG, "OTA error: no update partition found");
    return false;
  }

  esp_http_client_config_t config = {};
  config.url               = url.c_str();
  config.timeout_ms        = 15000;
  config.buffer_size       = OTA_READ_BUF_SIZE;
  config.keep_alive_enable = false;

  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (client == nullptr) {
    ESP_LOGE(TAG, "OTA error: esp_http_client_init failed");
    return false;
  }

  char sta_mac[18]   = {};
  char ap_mac[18]    = {};
  char device_ip[24] = {};
  format_mac(ESP_MAC_WIFI_STA, sta_mac);
  format_mac(ESP_MAC_WIFI_SOFTAP, ap_mac);
  iizi_wifi_get_ip_str(device_ip, sizeof(device_ip));

  uint32_t flash_size = 0;
  esp_flash_get_size(nullptr, &flash_size);

  const std::string free_space   = std::to_string(update_partition->size);
  const std::string chip_size    = std::to_string(flash_size);
  const std::string ota_interval = std::to_string(s_cfg.interval_ms / 1000);
  const char *version            = iizi_wifi_mng_get_version();
  const char *hostname           = iizi_portal_get_hostname();
  const char *friendly           = iizi_get_parameter_value(s_cfg.friendly_param_key);

  esp_http_client_set_method(client, HTTP_METHOD_GET);
  esp_http_client_set_header(client, "User-Agent", "ESP32-http-Update");
  esp_http_client_set_header(client, "Cache-Control", "no-cache");
  esp_http_client_set_header(client, "x-ESP32-STA-MAC", sta_mac);
  esp_http_client_set_header(client, "x-ESP32-AP-MAC", ap_mac);
  esp_http_client_set_header(client, "x-ESP32-free-space", free_space.c_str());
  esp_http_client_set_header(client, "x-ESP32-chip-size", chip_size.c_str());
  esp_http_client_set_header(client, "x-ESP32-sdk-version", esp_get_idf_version());
  if (version != nullptr && version[0] != '\0') {
    esp_http_client_set_header(client, "x-ESP32-version", version);
  }
  esp_http_client_set_header(client, "x-ESP32-mode", "sketch");

  esp_http_client_set_header(client, "x-device-ip", device_ip);
  esp_http_client_set_header(client, "x-ota-check-endpoint", "/ota/check");
  esp_http_client_set_header(client, "x-ota-interval", ota_interval.c_str());
  if (hostname != nullptr && hostname[0] != '\0') {
    esp_http_client_set_header(client, "x-device-hostname", hostname);
  }
  if (friendly != nullptr && friendly[0] != '\0') {
    esp_http_client_set_header(client, "x-friendly-name", friendly);
  }

  esp_err_t err = esp_http_client_open(client, 0);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "OTA open failed: %s (0x%x)", esp_err_to_name(err),
             static_cast<unsigned>(err));
    esp_http_client_cleanup(client);
    return false;
  }

  const int64_t content_length = esp_http_client_fetch_headers(client);
  if (content_length < 0) {
    ESP_LOGE(TAG, "OTA fetch headers failed: %lld",
             static_cast<long long>(content_length));
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  const int status_code = esp_http_client_get_status_code(client);
  if (status_code == 304) {
    ESP_LOGI(TAG, "no update found");
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  if (status_code != 200) {
    ESP_LOGW(TAG, "OTA failed: HTTP %d", status_code);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  if (content_length > 0 &&
      static_cast<uint64_t>(content_length) > update_partition->size) {
    ESP_LOGE(TAG, "OTA failed: image (%lld) > partition (%lu)",
             static_cast<long long>(content_length),
             static_cast<unsigned long>(update_partition->size));
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  esp_ota_handle_t ota_handle = 0;
  const size_t expected_size  = content_length > 0
                                    ? static_cast<size_t>(content_length)
                                    : OTA_WITH_SEQUENTIAL_WRITES;
  err = esp_ota_begin(update_partition, expected_size, &ota_handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_ota_begin failed: %s (0x%x)", esp_err_to_name(err),
             static_cast<unsigned>(err));
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  ESP_LOGI(TAG, "start updating...");
  s_in_progress.store(true, std::memory_order_release);

  char *buf = static_cast<char *>(malloc(OTA_READ_BUF_SIZE));
  if (buf == nullptr) {
    ESP_LOGE(TAG, "OTA error: malloc failed");
    esp_ota_abort(ota_handle);
    s_in_progress.store(false, std::memory_order_release);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return false;
  }

  int total_written = 0;
  int last_logged   = 0;
  bool ok           = true;

  for (;;) {
    const int read_len = esp_http_client_read(client, buf, OTA_READ_BUF_SIZE);
    if (read_len < 0) {
      ESP_LOGE(TAG, "OTA read error: %d", read_len);
      ok = false;
      break;
    }
    if (read_len == 0) {
      if (esp_http_client_is_complete_data_received(client)) {
        break;
      }
      ESP_LOGE(TAG, "OTA error: incomplete response");
      ok = false;
      break;
    }

    err = esp_ota_write(ota_handle, buf, static_cast<size_t>(read_len));
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "esp_ota_write failed: %s (0x%x)", esp_err_to_name(err),
               static_cast<unsigned>(err));
      ok = false;
      break;
    }

    total_written += read_len;
    if (total_written - last_logged > 100000 ||
        (content_length > 0 && total_written == content_length)) {
      ESP_LOGI(TAG, "%d/%lld", total_written,
               static_cast<long long>(content_length));
      last_logged = total_written;
    }
  }

  free(buf);
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  s_in_progress.store(false, std::memory_order_release);

  if (!ok || total_written == 0 ||
      (content_length > 0 && total_written != content_length)) {
    if (content_length > 0 && total_written != content_length) {
      ESP_LOGE(TAG, "OTA error: size mismatch (%d/%lld)", total_written,
               static_cast<long long>(content_length));
    }
    esp_ota_abort(ota_handle);
    return false;
  }

  err = esp_ota_end(ota_handle);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_ota_end failed: %s (0x%x)", esp_err_to_name(err),
             static_cast<unsigned>(err));
    return false;
  }

  err = esp_ota_set_boot_partition(update_partition);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_ota_set_boot_partition failed: %s (0x%x)",
             esp_err_to_name(err), static_cast<unsigned>(err));
    return false;
  }

  ESP_LOGI(TAG, "update complete");
  return true;
}

void iizi_ota_loop() {
  if (!s_initialized.load(std::memory_order_acquire)) return;
  if (!iizi_wifi_is_connected()) return;

  const uint32_t now = now_ms();
  const bool forced  = s_check_now.exchange(false, std::memory_order_acq_rel);
  if (!forced && (now - s_last_check_ms) < s_cfg.interval_ms) {
    return;
  }

  const std::string host = trim_copy(iizi_get_parameter_value(s_cfg.host_param_key));
  if (host.empty()) {
    s_last_check_ms = now - s_cfg.interval_ms + EMPTY_HOST_BACKOFF_MS;
    return;
  }

  const std::string port_s = trim_copy(iizi_get_parameter_value(s_cfg.port_param_key));
  int port                 = port_s.empty() ? 80 : std::atoi(port_s.c_str());
  if (port <= 0 || port > 65535) {
    port = 80;
  }

  s_last_check_ms = now;

  std::string uri = trim_copy(iizi_get_parameter_value(s_cfg.path_param_key));
  if (uri.empty()) {
    uri = "/";
  } else if (uri.front() != '/') {
    uri.insert(uri.begin(), '/');
  }
  if (uri.back() != '/') {
    uri.push_back('/');
  }

  const std::string ch = trim_copy(iizi_get_parameter_value(s_cfg.channel_param_key));
  uri += s_cfg.hw_handle;
  uri += "?rev=" + std::to_string(s_cfg.hw_revision) + "&ch=" + ch;

  const std::string url = "http://" + host + ":" + std::to_string(port) + uri;
  ESP_LOGI(TAG, "checking updates: %s", url.c_str());

  if (perform_http_ota(url)) {
    ESP_LOGI(TAG, "OTA succeeded, restarting...");
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
  }
}

static esp_err_t OPTIONS_ota_check_handler(httpd_req_t *req) {
  httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
  httpd_resp_set_status(req, "204 No Content");
  return httpd_resp_send(req, nullptr, 0);
}

static esp_err_t POST_ota_check_handler(httpd_req_t *req) {
  ESP_LOGI(TAG, "/ota/check triggered");
  iizi_ota_trigger_check();
  httpd_resp_set_hdr(req, "Access-Control-Allow-Private-Network", "true");
  httpd_resp_set_type(req, "text/plain");
  return httpd_resp_sendstr(req, "ok");
}

void iizi_ota_routes_add(httpd_handle_t server) {
  if (server == nullptr) return;

  static const httpd_uri_t uris[] = {
      {.uri      = "/ota/check",
       .method   = HTTP_OPTIONS,
       .handler  = OPTIONS_ota_check_handler,
       .user_ctx = nullptr},
      {.uri      = "/ota/check",
       .method   = HTTP_POST,
       .handler  = POST_ota_check_handler,
       .user_ctx = nullptr},
  };

  for (const auto &uri : uris) {
    httpd_register_uri_handler(server, &uri);
  }
}

#endif  // IIZI_ENABLE_OTA
