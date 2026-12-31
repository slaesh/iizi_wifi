#ifndef __WIFI_ROUTES_H__
#define __WIFI_ROUTES_H__

#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <esp_http_server.h>

void wifi_routes_add(httpd_handle_t server);

#endif  // __WIFI_ROUTES_H__
