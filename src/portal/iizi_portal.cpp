#include "iizi_portal.h"

#include <esp_log.h>
#include <esp_mac.h>
#include <esp_netif.h>
#include <esp_wifi.h>
#include <stdio.h>
#include <string.h>

#include "../dns_server/dns_server.h"
#include "../webserver/webserver.h"

static const char *TAG = "iizi_portal";

static char iizi_portal_hostname[32 + 1] = "";

void iizi_portal_set_hostname(const char *hostname) {
  if (hostname == nullptr || hostname[0] == '\0') {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(iizi_portal_hostname, sizeof(iizi_portal_hostname),
             "iizi_%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);
  } else {
    strncpy(iizi_portal_hostname, hostname, sizeof(iizi_portal_hostname) - 1);
    iizi_portal_hostname[sizeof(iizi_portal_hostname) - 1] = '\0';
  }

  esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  if (sta != nullptr) {
    esp_netif_set_hostname(sta, iizi_portal_hostname);
  }
}

const char *iizi_portal_get_hostname() { return iizi_portal_hostname; }

bool iizi_portal_is_open() {
  wifi_mode_t mode = WIFI_MODE_NULL;
  if (esp_wifi_get_mode(&mode) != ESP_OK) return false;
  return mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA;
}

void iizi_portal_open(uint32_t /*timeout*/) {
  if (iizi_portal_is_open()) return;

  // Always use APSTA so WiFi scans work reliably while the portal is open.
  const wifi_mode_t next_mode = WIFI_MODE_APSTA;

  char ap_ssid[33] = {};
  snprintf(ap_ssid, sizeof(ap_ssid), "iizi_%s", iizi_portal_hostname);
  const size_t ap_ssid_len = strnlen(ap_ssid, sizeof(wifi_config_t::ap.ssid));

  wifi_config_t ap_cfg = {};
  memcpy(ap_cfg.ap.ssid, ap_ssid, ap_ssid_len);
  ap_cfg.ap.ssid_len       = static_cast<uint8_t>(ap_ssid_len);
  ap_cfg.ap.max_connection = 4;
  ap_cfg.ap.authmode       = WIFI_AUTH_OPEN;

  ESP_LOGI(TAG, "opening AP '%s' (mode=%d)", ap_ssid, next_mode);
  esp_err_t err = esp_wifi_set_mode(next_mode);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_set_mode(APSTA) failed: %s", esp_err_to_name(err));
  }
  err = esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_set_config(AP) failed: %s", esp_err_to_name(err));
  }
  err = esp_wifi_start();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "esp_wifi_start failed: %s", esp_err_to_name(err));
  }

  dns_server_init();
  webserver_start();
}

void iizi_portal_close() {
  dns_server_stop();

  wifi_mode_t mode = WIFI_MODE_NULL;
  esp_wifi_get_mode(&mode);
  if (mode == WIFI_MODE_APSTA || mode == WIFI_MODE_AP) {
    ESP_LOGI(TAG, "closing AP");
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();
  }
}

uint8_t iizi_portal_clients_connected() {
  wifi_sta_list_t sta_list = {};
  if (esp_wifi_ap_get_sta_list(&sta_list) != ESP_OK) return 0;
  return static_cast<uint8_t>(sta_list.num);
}
