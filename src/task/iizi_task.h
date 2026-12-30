#ifndef __IIZI_TASK_H__
#define __IIZI_TASK_H__

#include <stdint.h>

void iizi_create_task();
void iizi_task_request_portal_open(uint32_t timeout_ms = 0);
void iizi_task_request_portal_close();
void iizi_task_request_wifi_scan();
void iizi_task_request_wifi_reconnect();
void iizi_task_request_device_reset();
bool iizi_task_is_wifi_scan_requested();

#endif  // __IIZI_TASK_H__
