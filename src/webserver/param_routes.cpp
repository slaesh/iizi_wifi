#include "param_routes.h"

#include <ArduinoJson.h>
#include <esp_log.h>
#include <string>

#include "../storage/custom_param_storage.h"
#include "html/html.h"
#include "webserver.h"
#include "webserver_config.h"

static const char *TAG = "iizi_param_routes";

static esp_err_t GET_params_page(httpd_req_t *req) {
  httpd_resp_set_type(req, HTTP_CONTENT_TYPE_HTML);
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  return httpd_resp_send(req, reinterpret_cast<const char *>(PARAMS_HTML_GZ),
                         PARAMS_HTML_GZ_LEN);
}

static esp_err_t GET_params_query_handler(httpd_req_t *req) {
  JsonDocument json;
  json["n_params"] = cps_custom_parameter_count();
  JsonArray params = json["params"].to<JsonArray>();
  cps_to_json_array(params);

  std::string out;
  serializeJson(json, out);
  return iizi_http_send_json(req, out);
}

static esp_err_t POST_params_save_handler(httpd_req_t *req) {
  std::string body;
  if (!iizi_http_read_body(req, body, 4096)) {
    return iizi_http_send_status(req, "400 Bad Request", "invalid body");
  }

  JsonDocument doc;
  const auto err = deserializeJson(doc, body);
  if (err) {
    ESP_LOGE(TAG, "/params-save JSON error: %s", err.c_str());
    return iizi_http_send_status(req, "400 Bad Request", "invalid json");
  }

  JsonArray params = doc["params"].as<JsonArray>();
  if (params.isNull()) {
    return iizi_http_send_status(req, "400 Bad Request",
                                 "missing params array");
  }

  ESP_LOGI(TAG, "POST /params-save: saving %u params",
           static_cast<unsigned>(params.size()));
  cps_read_from_array(params);
  if (!cps_save()) {
    return iizi_http_send_status(req, "500 Internal Server Error",
                                 "failed to save parameters");
  }

  return iizi_http_send_status(req, "200 OK", "ok");
}

void param_routes_add(httpd_handle_t server) {
  static const httpd_uri_t uris[] = {
      {.uri = EAF_WM_WEBSERVER_PREFIX "/params",
       .method = HTTP_GET,
       .handler = GET_params_page,
       .user_ctx = nullptr},
      {.uri = EAF_WM_WEBSERVER_PREFIX "/params-query",
       .method = HTTP_GET,
       .handler = GET_params_query_handler,
       .user_ctx = nullptr},
      {.uri = EAF_WM_WEBSERVER_PREFIX "/params-save",
       .method = HTTP_POST,
       .handler = POST_params_save_handler,
       .user_ctx = nullptr},
  };

  for (const auto &uri : uris) {
    httpd_register_uri_handler(server, &uri);
  }
}
