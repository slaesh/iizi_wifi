#define __STORAGE_INIT_C__

#include <LittleFS.h>

#include "FS.h"

#define FileFS LittleFS

bool storage_init() {
  const auto fsInitOk = FileFS.begin(true);
  if (fsInitOk) return true;

  Serial.println(F("LittleFS mount failed! Already tried formatting."));

  if (!FileFS.begin()) {
    vTaskDelay(100 / portTICK_PERIOD_MS);
    Serial.println(F("LittleFS init failed! Continuing without persistent storage."));
    return false;
  }

  return true;
}
