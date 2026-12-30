#ifndef __IIZI_WIFI_H__
#define __IIZI_WIFI_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

struct t_iizi_scanned_net {
  std::string ssid;
  int8_t rssi;
};

void iizi_wifi_init();
void iizi_wifi_disable_driver_nvs();
void iizi_wifi_start_sta();
bool iizi_wifi_is_connected();
bool iizi_wifi_get_ip_str(char *out, size_t len);
bool iizi_wifi_get_ssid(char *out, size_t len);
int8_t iizi_wifi_get_rssi();
void iizi_wifi_start_a_scan();
bool iizi_wifi_is_scanning();
void iizi_wifi_get_scan_results(std::vector<t_iizi_scanned_net> &out);
void iizi_wifi_trigger_reconnect();
void iizi_wifi_loop();

#endif  // __IIZI_WIFI_H__
