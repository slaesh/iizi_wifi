#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>

#include "iizi_wifi_mng.h"

static const char *TAG = "iizi_example";

static const char *get_uptime_str() {
  static char buf[16];
  const uint32_t sec = static_cast<uint32_t>(esp_timer_get_time() / 1000000ULL);
  snprintf(buf, sizeof(buf), "%lus", static_cast<unsigned long>(sec));
  return buf;
}

static const t_iizi_device_info device_infos[] = {
    {.key = "hw", .label = "hw", .value = "esp32dev", .getter = nullptr},
    {.key = "uptime", .label = "uptime", .value = nullptr, .getter = get_uptime_str},
};

#if defined(ARDUINO) && defined(CONFIG_AUTOSTART_ARDUINO)
void setup() {
  ESP_LOGI(TAG, "Starting iizi_wifi Arduino example");
  iizi_wifi_mng_set_version("0.1.0-arduino");
  iizi_wifi_mng_set_device_info(
      device_infos, sizeof(device_infos) / sizeof(device_infos[0]));
  iizi_wifi_mng_init("iizi-example");
}

void loop() {
  delay(1000);
}
#else
extern "C" void app_main(void) {
  ESP_LOGI(TAG, "Starting iizi_wifi ESP-IDF example");
  iizi_wifi_mng_set_version("0.1.0-idf");
  iizi_wifi_mng_set_device_info(
      device_infos, sizeof(device_infos) / sizeof(device_infos[0]));
  iizi_wifi_mng_init("iizi-example");

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
#endif
