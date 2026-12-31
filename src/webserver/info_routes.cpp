#include "info_routes.h"

#include <ArduinoJson.h>
#include <string>

#include "../iizi_device_info.h"
#include "../portal/iizi_portal.h"
#include "../wifi/iizi_wifi.h"
#include "webserver.h"
#include "webserver_config.h"

static const char *s_fw_version          = nullptr;
static const t_iizi_device_info *s_infos = nullptr;
static uint16_t s_n_infos                = 0;

void iizi_wifi_mng_set_version(const char *version) { s_fw_version = version; }

const char *iizi_wifi_mng_get_version() { return s_fw_version; }

void iizi_wifi_mng_set_device_info(const t_iizi_device_info *infos,
                                   uint16_t n_infos) {
  s_infos   = infos;
  s_n_infos = infos ? n_infos : 0;
}

static const char *resolve_info_value(const t_iizi_device_info &entry) {
  if (entry.getter != nullptr) {
    const char *v = entry.getter();
    return v ? v : "";
  }
  return entry.value ? entry.value : "";
}

std::string iizi_escape_html(const std::string &input) {
  std::string out;
  out.reserve(input.size());
  for (char c : input) {
    switch (c) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '"':
        out += "&quot;";
        break;
      case '\'':
        out += "&#39;";
        break;
      default:
        out += c;
        break;
    }
  }
  return out;
}

std::string iizi_render_device_info_html() {
  std::string html;

  if (s_fw_version != nullptr && s_fw_version[0] != '\0') {
    html += "<span>version: ";
    html += iizi_escape_html(s_fw_version);
    html += "</span><br>";
  }

  for (uint16_t i = 0; i < s_n_infos; ++i) {
    const char *label = s_infos[i].label ? s_infos[i].label : s_infos[i].key;
    if (!label) continue;
    const char *val = resolve_info_value(s_infos[i]);
    html += "<span>";
    html += iizi_escape_html(label);
    html += ": ";
    html += iizi_escape_html(val);
    html += "</span><br>";
  }

  return html;
}

static esp_err_t GET_info_handler(httpd_req_t *req) {
  JsonDocument doc;

  doc["hostname"]  = iizi_portal_get_hostname();
  doc["ap_active"] = iizi_portal_is_open();

  if (s_fw_version != nullptr && s_fw_version[0] != '\0') {
    doc["version"] = s_fw_version;
  }

  JsonObject wifi      = doc["wifi"].to<JsonObject>();
  const bool connected = iizi_wifi_is_connected();
  wifi["connected"]    = connected;
  if (connected) {
    char ssid_buf[33] = {};
    char ip_buf[24]   = {};
    iizi_wifi_get_ssid(ssid_buf, sizeof(ssid_buf));
    iizi_wifi_get_ip_str(ip_buf, sizeof(ip_buf));
    wifi["ssid"] = std::string(ssid_buf);
    wifi["rssi"] = iizi_wifi_get_rssi();
    wifi["ip"]   = std::string(ip_buf);
  }

  if (s_n_infos > 0) {
    JsonArray infoArr = doc["info"].to<JsonArray>();
    for (uint16_t i = 0; i < s_n_infos; ++i) {
      JsonObject item = infoArr.add<JsonObject>();
      item["key"]     = s_infos[i].key ? s_infos[i].key : "";
      item["label"]   = s_infos[i].label ? s_infos[i].label : "";
      item["value"]   = resolve_info_value(s_infos[i]);
    }
  }

  std::string out;
  serializeJson(doc, out);
  return iizi_http_send_json(req, out);
}

void info_routes_add(httpd_handle_t server) {
#ifndef IIZI_DISABLE_INFO_ROUTE
  static const httpd_uri_t info_uri = {
      .uri      = EAF_WM_WEBSERVER_PREFIX "/info",
      .method   = HTTP_GET,
      .handler  = GET_info_handler,
      .user_ctx = nullptr,
  };
  httpd_register_uri_handler(server, &info_uri);
#else
  (void)server;
#endif
}
