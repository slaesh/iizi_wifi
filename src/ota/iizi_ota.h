#ifndef __IIZI_OTA_H__
#define __IIZI_OTA_H__

#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <esp_http_server.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  const char *hw_handle;           // required, e.g. "hcl-relay"
  uint16_t hw_revision;            // default 1 if 0
  uint32_t interval_ms;            // default 30 * 60 * 1000 if 0
  uint32_t initial_delay_ms;       // default 10 * 1000 if 0
  const char *host_param_key;      // default "ota_s"
  const char *port_param_key;      // default "ota_p"
  const char *path_param_key;      // default "ota_u"
  const char *channel_param_key;   // default "ota_c"
  const char *friendly_param_key;  // default "frnd_n"
} t_iizi_ota_config;

#ifdef IIZI_ENABLE_OTA
void iizi_ota_init(const t_iizi_ota_config *cfg);
void iizi_ota_init_simple(const char *hw_handle, uint16_t hw_revision = 1,
                          uint32_t interval_ms = 30 * 60 * 1000);
void iizi_ota_trigger_check();
void iizi_ota_loop();
bool iizi_ota_in_progress();
void iizi_ota_routes_add(httpd_handle_t server);
#endif

#endif  // __IIZI_OTA_H__
