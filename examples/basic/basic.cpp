#include <Arduino.h>
#include <iizi_wifi_mng.h>

void setup() {
  Serial.begin(115200);
  iizi_wifi_mng_init("iizi-example");
}

void loop() {
  delay(1000);
}
