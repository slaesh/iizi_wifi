#include <Arduino.h>
#include <iizi_wifi_mng.h>

static const char *get_uptime_str() {
  static char buf[16];
  snprintf(buf, sizeof(buf), "%lus", millis() / 1000);
  return buf;
}

static const t_iizi_device_info device_infos[] = {
    {.key = "hw", .label = "hw", .value = "esp32dev", .getter = nullptr},
    {.key = "uptime", .label = "uptime", .value = nullptr, .getter = get_uptime_str},
};

void setup() {
  Serial.begin(115200);
  iizi_wifi_mng_set_version("0.0.15");
  iizi_wifi_mng_set_device_info(
      device_infos, sizeof(device_infos) / sizeof(device_infos[0]));
  iizi_wifi_mng_init("iizi-example");
}

void loop() {
  delay(1000);
}
