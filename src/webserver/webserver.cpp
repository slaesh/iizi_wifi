#include "webserver.h"

#include <esp_log.h>
#include <esp_netif.h>
#include <string.h>
#include <strings.h>
#include <string>

#include "../portal/iizi_portal.h"
#include "../ota/iizi_ota.h"
#include "../storage/wifi_credential_storage.h"
#include "../task/iizi_task.h"
#include "../wifi/iizi_wifi.h"
#include "html/html.h"
#include "info_routes.h"
#include "param_routes.h"
#include "wifi_routes.h"

static const char *TAG      = "iizi_httpd";
static httpd_handle_t s_srv = nullptr;

static void replace_all(std::string &s, const char *needle,
                        const std::string &replacement) {
  const size_t nlen = strlen(needle);
  size_t pos        = 0;
  while ((pos = s.find(needle, pos)) != std::string::npos) {
    s.replace(pos, nlen, replacement);
    pos += replacement.size();
  }
}

static void add_cors_headers(httpd_req_t *req) {
#ifdef IIZI_ENABLE_CORS
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, PUT");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "*");
#else
  (void)req;
#endif
}

bool iizi_http_read_body(httpd_req_t *req, std::string &out, size_t max_len) {
  if (req->content_len <= 0 || static_cast<size_t>(req->content_len) > max_len) {
    return false;
  }
  out.assign(static_cast<size_t>(req->content_len), '\0');
  size_t received = 0;
  int timeouts    = 0;
  while (received < static_cast<size_t>(req->content_len)) {
    const int ret =
        httpd_req_recv(req, &out[received],
                       static_cast<size_t>(req->content_len) - received);
    if (ret <= 0) {
      if (ret == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= 2) continue;
      return false;
    }
    timeouts = 0;
    received += static_cast<size_t>(ret);
  }
  return true;
}

esp_err_t iizi_http_send_json(httpd_req_t *req, const std::string &json) {
  add_cors_headers(req);
  httpd_resp_set_type(req, HTTP_CONTENT_TYPE_JSON);
  return httpd_resp_send(req, json.data(), json.size());
}

esp_err_t iizi_http_send_status(httpd_req_t *req, const char *status,
                                const char *body) {
  add_cors_headers(req);
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, HTTP_CONTENT_TYPE_TEXT);
  return httpd_resp_sendstr(req, body ? body : "");
}

static bool get_ap_ip_str(char *out, size_t len) {
  esp_netif_t *ap = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  if (ap == nullptr) return false;
  esp_netif_ip_info_t info = {};
  if (esp_netif_get_ip_info(ap, &info) != ESP_OK) return false;
  snprintf(out, len, IPSTR, IP2STR(&info.ip));
  return true;
}

static bool captive_redirect_if_needed(httpd_req_t *req) {
  if (!iizi_portal_is_open()) return false;

  char host_buf[128] = {};
  if (httpd_req_get_hdr_value_str(req, "Host", host_buf, sizeof(host_buf)) !=
      ESP_OK) {
    return false;
  }

  // Strip port if present
  char *colon = strchr(host_buf, ':');
  if (colon != nullptr) *colon = '\0';

  const char *hostname = iizi_portal_get_hostname();
  char mdns_host[64]   = {};
  snprintf(mdns_host, sizeof(mdns_host), "%s.local", hostname);

  char ap_ip[24] = {};
  if (!get_ap_ip_str(ap_ip, sizeof(ap_ip))) return false;

  char sta_ip[24]    = {};
  const bool has_sta = iizi_wifi_get_ip_str(sta_ip, sizeof(sta_ip));

  if (strcasecmp(host_buf, hostname) == 0 ||
      strcasecmp(host_buf, mdns_host) == 0 ||
      strcmp(host_buf, ap_ip) == 0 ||
      (has_sta && strcmp(host_buf, sta_ip) == 0)) {
    return false;
  }

  char redirect_url[64] = {};
  snprintf(redirect_url, sizeof(redirect_url), "http://%s/", ap_ip);
  ESP_LOGI(TAG, "captive redirect '%s' -> '%s'", host_buf, redirect_url);

  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", redirect_url);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_send(req, nullptr, 0);
  return true;
}

static esp_err_t GET_index_handler(httpd_req_t *req) {
  if (captive_redirect_if_needed(req)) {
    return ESP_OK;
  }

  std::string html(INDEX_HTML);
  replace_all(html, "{{hostname}}",
              iizi_escape_html(iizi_portal_get_hostname()));

  std::string wifi_info = "not connected";
  char ssid_buf[33]     = {};
  if (iizi_wifi_get_ssid(ssid_buf, sizeof(ssid_buf))) {
    wifi_info = "connected to <b>" + iizi_escape_html(ssid_buf) + "</b>";
  }
  replace_all(html, "{{wifi}}", wifi_info);

  char ip_buf[24] = "0.0.0.0";
  iizi_wifi_get_ip_str(ip_buf, sizeof(ip_buf));
  replace_all(html, "{{ip}}", ip_buf);
  replace_all(html, "{{device_info}}", iizi_render_device_info_html());
  const bool can_close_ap =
      iizi_portal_is_open() && wcs_stored_credentials_count() > 0;
  replace_all(html, "{{close_ap_btn_disabled}}",
              can_close_ap ? "" : "disabled");

  add_cors_headers(req);
  httpd_resp_set_type(req, HTTP_CONTENT_TYPE_HTML);
  return httpd_resp_send(req, html.data(), html.size());
}

static esp_err_t POST_close_handler(httpd_req_t *req) {
  if (wcs_stored_credentials_count() == 0) {
    return iizi_http_send_status(req, "409 Conflict",
                                 "cannot close AP without saved credentials");
  }
  esp_err_t err = iizi_http_send_status(req, "200 OK", "ok");
  iizi_task_request_portal_close();
  return err;
}

static esp_err_t POST_reset_handler(httpd_req_t *req) {
  esp_err_t err = iizi_http_send_status(req, "200 OK", "ok");
  iizi_task_request_device_reset();
  return err;
}

static esp_err_t HTTP_404_handler(httpd_req_t *req, httpd_err_code_t /*err*/) {
  if (captive_redirect_if_needed(req)) {
    return ESP_OK;
  }
  return iizi_http_send_status(req, "404 Not Found", "404");
}

httpd_handle_t webserver_init() {
  if (s_srv != nullptr) return s_srv;

  httpd_config_t config   = HTTPD_DEFAULT_CONFIG();
  config.max_uri_handlers = 20;
  config.stack_size       = 6144;
  config.lru_purge_enable = true;

  if (httpd_start(&s_srv, &config) != ESP_OK) {
    ESP_LOGE(TAG, "httpd_start failed");
    return nullptr;
  }

  static const httpd_uri_t index_uri = {
      .uri = "/", .method = HTTP_GET, .handler = GET_index_handler, .user_ctx = nullptr};
  static const httpd_uri_t close_uri = {
      .uri = "/close", .method = HTTP_POST, .handler = POST_close_handler, .user_ctx = nullptr};
  static const httpd_uri_t reset_uri = {
      .uri = "/reset", .method = HTTP_POST, .handler = POST_reset_handler, .user_ctx = nullptr};

  httpd_register_uri_handler(s_srv, &index_uri);
  httpd_register_uri_handler(s_srv, &close_uri);
  httpd_register_uri_handler(s_srv, &reset_uri);

  info_routes_add(s_srv);
  wifi_routes_add(s_srv);
  param_routes_add(s_srv);
#ifdef IIZI_ENABLE_OTA
  iizi_ota_routes_add(s_srv);
#endif

  httpd_register_err_handler(s_srv, HTTPD_404_NOT_FOUND, HTTP_404_handler);

  ESP_LOGI(TAG, "esp_http_server started on port %d", config.server_port);
  return s_srv;
}

void webserver_start() { webserver_init(); }

httpd_handle_t webserver_instance() { return s_srv; }
