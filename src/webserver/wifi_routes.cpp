
#define __WIFI_ROUTES_C__

#include "wifi_routes.h"

#include <ArduinoJson.h>
#include <WiFi.h>
#include <vector>

#include "../storage/wifi_credential_storage.h"
#include "../task/iizi_task.h"
#include "../wifi/iizi_wifi.h"
#include "AsyncJson.h"
#include "html/html.h"
#include "webserver_config.h"

void GET_wifi_page(AsyncWebServerRequest *request) {
  auto *response = request->beginResponse(200, HTTP_CONTENT_TYPE_HTML,
                                          WIFI_HTML_GZ, WIFI_HTML_GZ_LEN);
  response->addHeader("Content-Encoding", "gzip");
  request->send(response);
}

void GET_wifi_scan_results_handler(AsyncWebServerRequest *request) {
  const bool is_scanning = iizi_wifi_is_scanning();
  int16_t raw_networks   = WiFi.scanComplete();
  if (raw_networks < 0 || is_scanning) {
    raw_networks = 0;
  }

  struct ScannedNet {
    String ssid;
    int32_t rssi;
  };
  std::vector<ScannedNet> unique_nets;
  unique_nets.reserve(raw_networks);

  for (int16_t i = 0; i < raw_networks; ++i) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    const int32_t rssi = WiFi.RSSI(i);

    bool merged = false;
    for (auto &existing : unique_nets) {
      if (existing.ssid == ssid) {
        if (rssi > existing.rssi) {
          existing.rssi = rssi;
        }
        merged = true;
        break;
      }
    }
    if (!merged) {
      unique_nets.push_back({ssid, rssi});
    }
  }

  size_t ssid_bytes = 0;
  for (const auto &net : unique_nets) {
    ssid_bytes += net.ssid.length() + 1;
  }

  const size_t n_unique = unique_nets.size();
  const size_t json_size =
      JSON_OBJECT_SIZE(3 /* is_scanning, n_networks, networks */) +
      JSON_ARRAY_SIZE(n_unique) + n_unique * JSON_ARRAY_SIZE(2 /* ssid, rssi */) +
      ssid_bytes + 64;

  DynamicJsonDocument json(json_size);
  json["is_scanning"] = is_scanning;
  json["n_networks"]  = n_unique;

  const auto networks = json.createNestedArray("networks");
  for (const auto &net : unique_nets) {
    const auto tmp_arr = networks.createNestedArray();
    tmp_arr.add(net.ssid);
    tmp_arr.add(net.rssi);
  }

  const auto response = request->beginResponseStream(HTTP_CONTENT_TYPE_JSON);
  serializeJson(json, *response);
  request->send(response);
}

void GET_wifi_query_handler(AsyncWebServerRequest *request) {
  const auto json_size =
      JSON_OBJECT_SIZE(2 /* credentials, n_credentials */) +
      wcs_calculate_json_array_size(true) + 64;
  DynamicJsonDocument json(json_size);

  const auto credentials = json.createNestedArray("credentials");

  wcs_to_json_array(credentials);

  json["n_credentials"] = credentials.size();

  const auto response = request->beginResponseStream(HTTP_CONTENT_TYPE_JSON);
  serializeJson(json, *response);
  request->send(response);
}

void wifi_routes_add(AsyncWebServer &webserver) {
  webserver.on(EAF_WM_WEBSERVER_PREFIX "/wifi", HTTP_GET, GET_wifi_page);

  webserver.on(EAF_WM_WEBSERVER_PREFIX "/wifi-scan-results", HTTP_GET,
               GET_wifi_scan_results_handler);

  webserver.on(EAF_WM_WEBSERVER_PREFIX "/wifi-start-scan", HTTP_POST,
               [](AsyncWebServerRequest *request) {
                 iizi_task_request_wifi_scan();
                 request->send(200, HTTP_CONTENT_TYPE_TEXT, "ok");
               });

  webserver.on(EAF_WM_WEBSERVER_PREFIX "/wifi-query", HTTP_GET,
               GET_wifi_query_handler);

  auto *save_handler = new AsyncCallbackJsonWebHandler(
      EAF_WM_WEBSERVER_PREFIX "/wifi-save",
      [](AsyncWebServerRequest *request, JsonVariant &json) {
        auto creds = json["creds"].as<JsonArray>();
        if (creds.isNull()) {
          return request->send(400, HTTP_CONTENT_TYPE_TEXT,
                               "missing creds array");
        }

        Serial.printf("/wifi-save: creds size: %u\n",
                      static_cast<unsigned>(creds.size()));

        wcs_read_from_array(creds);
        if (!wcs_save()) {
          return request->send(500, HTTP_CONTENT_TYPE_TEXT,
                               "failed to save wifi credentials");
        }

        iizi_task_request_wifi_reconnect();
        request->send(200, HTTP_CONTENT_TYPE_TEXT, "ok");
      });
  save_handler->setMethod(HTTP_POST);
  webserver.addHandler(save_handler);
}
