#include "iizi_wifi_mng.h"

#include "portal/iizi_portal.h"
#include "storage/custom_param_storage.h"
#include "storage/storage_init.h"
#include "storage/wifi_credential_storage.h"
#include "task/iizi_task.h"
#include "webserver/webserver.h"
#include "wifi/iizi_wifi.h"

void iizi_wifi_mng_init(const char *hostname, bool start_webserver) {
  storage_init();
  iizi_wifi_init();

  // Set hostname AFTER netif init and BEFORE starting WiFi
  iizi_portal_set_hostname(hostname);

  wcs_init();
  iizi_wifi_disable_driver_nvs();

  iizi_wifi_start_sta();

  if (start_webserver) {
    webserver_start();
  }

  iizi_create_task();
}

void iizi_app_parameters(t_iizi_app_parameter *params, const uint16_t n_params,
                         bool read_config) {
  cps_init(params, n_params, read_config);
}

void iizi_wifi_mng_open_portal(uint32_t timeout) {
  iizi_task_request_portal_open(timeout);
}

httpd_handle_t iizi_wifi_mng_webserver_instance() {
  return webserver_instance();
}
