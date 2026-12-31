
#include "../portal/iizi_portal.h"
#include "../storage/wifi_credential_storage.h"
#include "../task/iizi_task.h"
#include "ESPAsyncWebServer.h"
#include <WiFi.h>
#include "html/html.h"
#include "info_routes.h"
#include "param_routes.h"
#include "wifi_routes.h"

static AsyncWebServer asyncWebserver(80);
static bool asyncWebserverStarted = false;

static String strip_port(const String &host) {
  const int colon = host.indexOf(':');
  return colon >= 0 ? host.substring(0, colon) : host;
}

static bool already_redirected(AsyncWebServerRequest *request) {
  // Only perform captive-portal redirects while the AP is active
  if (!iizi_portal_is_open()) return false;
  if (request == nullptr || request->client() == nullptr) return false;

  const String host        = strip_port(request->host());
  const String ourHostname = iizi_portal_get_hostname();
  const String localIp     = request->client()->localIP().toString();

  // our hostname, mDNS hostname, or our local IP? no redirect needed
  if (host.equalsIgnoreCase(ourHostname) ||
      host.equalsIgnoreCase(ourHostname + ".local") ||
      host.equalsIgnoreCase(localIp)) {
    return false;
  }

  const String redirectRoute = String("http://") + localIp + "/";
  Serial.printf("captive redirect '%s' -> '%s'\n", host.c_str(),
                redirectRoute.c_str());

  auto *response = request->beginResponse(302, HTTP_CONTENT_TYPE_TEXT, "");
  response->addHeader("Location", redirectRoute);
  response->addHeader("Cache-Control", "no-store");
  request->send(response);

  return true;
}

AsyncWebServer *webserver_init() {
  asyncWebserver.reset();

#ifdef IIZI_ENABLE_CORS
  DefaultHeaders::Instance().addHeader("access-control-allow-origin", "*");
  DefaultHeaders::Instance().addHeader("access-control-allow-methods",
                                       "GET, POST, PUT");
  DefaultHeaders::Instance().addHeader("access-control-allow-headers", "*");
#endif

  asyncWebserver.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (already_redirected(request)) {
      return;
    }

    String idxHtml = INDEX_HTML;
    idxHtml.replace("{{hostname}}",
                    iizi_escape_html(String(iizi_portal_get_hostname())));

    String wifi_info             = "not connected";
    const auto is_wifi_connected = WiFi.status() == WL_CONNECTED;
    if (is_wifi_connected) {
      wifi_info = "connected to <b>" + iizi_escape_html(WiFi.SSID()) + "</b>";
    }

    idxHtml.replace("{{wifi}}", wifi_info);
    idxHtml.replace("{{ip}}", WiFi.localIP().toString());
    idxHtml.replace("{{device_info}}", iizi_render_device_info_html());
    const bool can_close_ap =
        (WiFi.getMode() & WIFI_MODE_AP) && wcs_stored_credentials_count() > 0;
    idxHtml.replace("{{close_ap_btn_disabled}}",
                    can_close_ap ? "" : "disabled");

    request->send(200, HTTP_CONTENT_TYPE_HTML, idxHtml);
  });

  asyncWebserver.on("/close", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (wcs_stored_credentials_count() == 0) {
      return request->send(409, HTTP_CONTENT_TYPE_TEXT,
                           "cannot close AP without saved credentials");
    }
    request->send(200, HTTP_CONTENT_TYPE_TEXT, "ok");
    iizi_task_request_portal_close();
  });

  asyncWebserver.on("/reset", HTTP_POST, [](AsyncWebServerRequest *request) {
    request->send(200, HTTP_CONTENT_TYPE_TEXT, "ok");
    iizi_task_request_device_reset();
  });

  info_routes_add(asyncWebserver);
  wifi_routes_add(asyncWebserver);
  param_routes_add(asyncWebserver);

  asyncWebserver.onNotFound([](AsyncWebServerRequest *request) {
    if (already_redirected(request)) {
      return;
    }

    request->send(404, HTTP_CONTENT_TYPE_TEXT, "404");
  });

  return &asyncWebserver;
}

void webserver_start() {
  if (asyncWebserverStarted) return;
  asyncWebserverStarted = true;
  asyncWebserver.begin();
}

AsyncWebServer *webserver_instance() { return &asyncWebserver; }
