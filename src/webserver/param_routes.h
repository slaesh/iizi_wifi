#ifndef __PARAM_ROUTES_H__
#define __PARAM_ROUTES_H__

#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <esp_http_server.h>

void param_routes_add(httpd_handle_t server);

#endif  // __PARAM_ROUTES_H__
