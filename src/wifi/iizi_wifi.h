#ifndef __IIZI_WIFI_H__
#define __IIZI_WIFI_H__

void iizi_wifi_start_a_scan();
bool iizi_wifi_is_scanning();
void iizi_wifi_trigger_reconnect();
void iizi_wifi_loop();

#endif  // __IIZI_WIFI_H__
