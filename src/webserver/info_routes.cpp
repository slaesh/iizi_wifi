#define __INFO_ROUTES_C__

#include "info_routes.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <vector>

#include "../iizi_device_info.h"
#include "../portal/iizi_portal.h"
#include "html/html.h"
#include "webserver_config.h"

static const char *s_fw_version               = nullptr;
static const t_iizi_device_info *s_infos      = nullptr;
static uint16_t s_n_infos                     = 0;

void iizi_wifi_mng_set_version(const char *version) { s_fw_version = version; }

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

String iizi_escape_html(const String &input) {
  String out;
  out.reserve(input.length());
  for (size_t i = 0; i < input.length(); ++i) {
    const char c = input.charAt(i);
    switch (c) {
      case '&':
        out += F("&amp;");
        break;
      case '<':
        out += F("&lt;");
        break;
      case '>':
        out += F("&gt;");
        break;
      case '"':
        out += F("&quot;");
        break;
      case '\'':
        out += F("&#39;");
        break;
      default:
        out += c;
        break;
    }
  }
  return out;
}

String iizi_render_device_info_html() {
  String html;

  if (s_fw_version != nullptr && s_fw_version[0] != '\0') {
    html += F("<span>version: ");
    html += iizi_escape_html(String(s_fw_version));
    html += F("</span><br>");
  }

  for (uint16_t i = 0; i < s_n_infos; ++i) {
    const char *label = s_infos[i].label ? s_infos[i].label : s_infos[i].key;
    if (!label) continue;
    const char *val = resolve_info_value(s_infos[i]);
    html += F("<span>");
    html += iizi_escape_html(String(label));
    html += F(": ");
    html += iizi_escape_html(String(val));
    html += F("</span><br>");
  }

  return html;
}

static void GET_info_handler(AsyncWebServerRequest *request) {
  std::vector<String> resolved_values;
  resolved_values.reserve(s_n_infos);
  size_t string_bytes = 256;
  for (uint16_t i = 0; i < s_n_infos; ++i) {
    if (s_infos[i].key) string_bytes += strlen(s_infos[i].key) + 1;
    if (s_infos[i].label) string_bytes += strlen(s_infos[i].label) + 1;
    String val = resolve_info_value(s_infos[i]);
    string_bytes += val.length() + 1;
    resolved_values.push_back(std::move(val));
  }

  const size_t capacity = JSON_OBJECT_SIZE(8) + JSON_ARRAY_SIZE(s_n_infos) +
                          s_n_infos * JSON_OBJECT_SIZE(3) + string_bytes;
  DynamicJsonDocument doc(capacity);

  doc["hostname"]  = iizi_portal_get_hostname();
  doc["ap_active"] = (WiFi.getMode() & WIFI_MODE_AP) != 0;

  if (s_fw_version != nullptr && s_fw_version[0] != '\0') {
    doc["version"] = s_fw_version;
  }

  JsonObject wifi = doc.createNestedObject("wifi");
  const bool connected = WiFi.status() == WL_CONNECTED;
  wifi["connected"]    = connected;
  if (connected) {
    wifi["ssid"] = WiFi.SSID();
    wifi["rssi"] = WiFi.RSSI();
    wifi["ip"]   = WiFi.localIP().toString();
  }

  if (s_n_infos > 0) {
    JsonArray infoArr = doc.createNestedArray("info");
    for (uint16_t i = 0; i < s_n_infos; ++i) {
      JsonObject item = infoArr.createNestedObject();
      item["key"]     = s_infos[i].key ? s_infos[i].key : "";
      item["label"]   = s_infos[i].label ? s_infos[i].label : "";
      item["value"]   = resolved_values[i];
    }
  }

  auto *response = request->beginResponseStream(HTTP_CONTENT_TYPE_JSON);
  serializeJson(doc, *response);
  request->send(response);
}

void info_routes_add(AsyncWebServer &webserver) {
#ifndef IIZI_DISABLE_INFO_ROUTE
  webserver.on(EAF_WM_WEBSERVER_PREFIX "/info", HTTP_GET, GET_info_handler);
#endif
}
