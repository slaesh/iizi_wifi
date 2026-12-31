#include "wifi_routes.h"

#include <ArduinoJson.h>
#include <esp_log.h>
#include <esp_wifi.h>
#include <string.h>
#include <string>
#include <vector>

#include "../storage/wifi_credential_storage.h"
#include "../task/iizi_task.h"
#include "../wifi/iizi_wifi.h"
#include "html/html.h"
#include "webserver.h"
#include "webserver_config.h"

static const char *TAG = "iizi_wifi_routes";

static esp_err_t GET_wifi_page(httpd_req_t *req) {
  httpd_resp_set_type(req, HTTP_CONTENT_TYPE_HTML);
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  return httpd_resp_send(req, reinterpret_cast<const char *>(WIFI_HTML_GZ),
                         WIFI_HTML_GZ_LEN);
}

static esp_err_t GET_wifi_scan_results_handler(httpd_req_t *req) {
  const bool is_scanning = iizi_wifi_is_scanning();

  std::vector<t_iizi_scanned_net> unique_nets;
  if (!is_scanning) {
    iizi_wifi_get_scan_results(unique_nets);
  }

  JsonDocument json;
  json["is_scanning"] = is_scanning;
  json["n_networks"]  = unique_nets.size();

  JsonArray networks = json["networks"].to<JsonArray>();
  for (const auto &net : unique_nets) {
    JsonArray tmp_arr = networks.add<JsonArray>();
    tmp_arr.add(net.ssid);
    tmp_arr.add(net.rssi);
  }

  std::string out;
  serializeJson(json, out);
  return iizi_http_send_json(req, out);
}

static esp_err_t POST_wifi_start_scan_handler(httpd_req_t *req) {
  iizi_task_request_wifi_scan();
  return iizi_http_send_status(req, "200 OK", "ok");
}

static esp_err_t GET_wifi_query_handler(httpd_req_t *req) {
  JsonDocument json;
  JsonArray credentials = json["credentials"].to<JsonArray>();
  wcs_to_json_array(credentials);
  json["n_credentials"] = credentials.size();

  std::string out;
  serializeJson(json, out);
  return iizi_http_send_json(req, out);
}

static esp_err_t POST_wifi_save_handler(httpd_req_t *req) {
  std::string body;
  if (!iizi_http_read_body(req, body, 2048)) {
    return iizi_http_send_status(req, "400 Bad Request", "invalid body");
  }

  JsonDocument doc;
  const auto err = deserializeJson(doc, body);
  if (err) {
    ESP_LOGE(TAG, "/wifi-save JSON error: %s", err.c_str());
    return iizi_http_send_status(req, "400 Bad Request", "invalid json");
  }

  JsonArray creds = doc["creds"].as<JsonArray>();
  if (creds.isNull()) {
    return iizi_http_send_status(req, "400 Bad Request", "missing creds array");
  }

  ESP_LOGI(TAG, "/wifi-save: creds size=%u",
           static_cast<unsigned>(creds.size()));

  wcs_read_from_array(creds);
  if (!wcs_save()) {
    return iizi_http_send_status(req, "500 Internal Server Error",
                                 "failed to save wifi credentials");
  }

  iizi_task_request_wifi_reconnect();
  return iizi_http_send_status(req, "200 OK", "ok");
}

void wifi_routes_add(httpd_handle_t server) {
  static const httpd_uri_t uris[] = {
      {.uri = EAF_WM_WEBSERVER_PREFIX "/wifi",
       .method = HTTP_GET,
       .handler = GET_wifi_page,
       .user_ctx = nullptr},
      {.uri = EAF_WM_WEBSERVER_PREFIX "/wifi-scan-results",
       .method = HTTP_GET,
       .handler = GET_wifi_scan_results_handler,
       .user_ctx = nullptr},
      {.uri = EAF_WM_WEBSERVER_PREFIX "/wifi-start-scan",
       .method = HTTP_POST,
       .handler = POST_wifi_start_scan_handler,
       .user_ctx = nullptr},
      {.uri = EAF_WM_WEBSERVER_PREFIX "/wifi-query",
       .method = HTTP_GET,
       .handler = GET_wifi_query_handler,
       .user_ctx = nullptr},
      {.uri = EAF_WM_WEBSERVER_PREFIX "/wifi-save",
       .method = HTTP_POST,
       .handler = POST_wifi_save_handler,
       .user_ctx = nullptr},
  };

  for (const auto &uri : uris) {
    httpd_register_uri_handler(server, &uri);
  }
}
