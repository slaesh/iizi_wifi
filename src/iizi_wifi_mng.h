#ifndef __IIZI_WIFI_MNG_H__
#define __IIZI_WIFI_MNG_H__

#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <esp_http_server.h>
#include <stdbool.h>
#include <stdint.h>

#include "iizi_app_parameters.h"
#include "iizi_device_info.h"
#ifdef IIZI_ENABLE_OTA
#include "ota/iizi_ota.h"
#endif

void iizi_wifi_mng_init(const char *hostname, bool start_webserver = true);
void iizi_wifi_mng_open_portal(uint32_t timeout = 0);
httpd_handle_t iizi_wifi_mng_webserver_instance();

#endif  // __IIZI_WIFI_MNG_H__
