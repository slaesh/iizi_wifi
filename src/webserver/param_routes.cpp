
#define __PARAM_ROUTES_C__

#include "param_routes.h"

#include <ArduinoJson.h>

#include "../storage/custom_param_storage.h"
#include "AsyncJson.h"
#include "html/html.h"
#include "webserver_config.h"

void GET_params_page(AsyncWebServerRequest *request) {
  auto *response = request->beginResponse(200, HTTP_CONTENT_TYPE_HTML,
                                          PARAMS_HTML_GZ, PARAMS_HTML_GZ_LEN);
  response->addHeader("Content-Encoding", "gzip");
  request->send(response);
}

void GET_params_query_handler(AsyncWebServerRequest *request) {
  const auto json_size = cps_calculate_full_json_array_size() +
                         JSON_OBJECT_SIZE(2 /* params, n_params */) + 64;

  DynamicJsonDocument json(json_size);

  json["n_params"]  = cps_custom_parameter_count();
  const auto params = json.createNestedArray("params");
  cps_to_json_array(params);

  const auto response = request->beginResponseStream(HTTP_CONTENT_TYPE_JSON);
  serializeJson(json, *response);
  request->send(response);
}

void param_routes_add(AsyncWebServer &webserver) {
  webserver.on(EAF_WM_WEBSERVER_PREFIX "/params", HTTP_GET, GET_params_page);

  webserver.on(EAF_WM_WEBSERVER_PREFIX "/params-query", HTTP_GET,
               GET_params_query_handler);

  auto *save_handler = new AsyncCallbackJsonWebHandler(
      EAF_WM_WEBSERVER_PREFIX "/params-save",
      [](AsyncWebServerRequest *request, JsonVariant &json) {
        const auto params = json["params"].as<JsonArray>();
        if (params.isNull()) {
          return request->send(400, HTTP_CONTENT_TYPE_TEXT,
                               "missing params array");
        }

        Serial.printf("POST /params-save :: saving %u params\n",
                      static_cast<unsigned>(params.size()));
        cps_read_from_array(params);
        if (!cps_save()) {
          return request->send(500, HTTP_CONTENT_TYPE_TEXT,
                               "failed to save parameters");
        }

        request->send(200, HTTP_CONTENT_TYPE_TEXT, "ok");
      },
      4096);  // Increase buffer to 4KB
  save_handler->setMethod(HTTP_POST);
  webserver.addHandler(save_handler);
}
