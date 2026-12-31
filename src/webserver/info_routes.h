#ifndef __INFO_ROUTES_H__
#define __INFO_ROUTES_H__

#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <esp_http_server.h>
#include <string>

void info_routes_add(httpd_handle_t server);
const char *iizi_wifi_mng_get_version();
std::string iizi_escape_html(const std::string &input);
std::string iizi_render_device_info_html();

#endif  // __INFO_ROUTES_H__
