#include "storage_init.h"

#include <esp_err.h>
#include <esp_log.h>
#include <nvs_flash.h>

#if defined(ARDUINO) && !__has_include(<esp_littlefs.h>)
#include <LittleFS.h>
#define IIZI_USE_ARDUINO_LITTLEFS 1
#else
#include <esp_littlefs.h>
#define IIZI_USE_ARDUINO_LITTLEFS 0
#endif

static const char *TAG = "iizi_storage";

#ifndef IIZI_LITTLEFS_BASE_PATH
#define IIZI_LITTLEFS_BASE_PATH "/littlefs"
#endif

#ifndef IIZI_LITTLEFS_PARTITION_LABEL
#define IIZI_LITTLEFS_PARTITION_LABEL "spiffs"
#endif

bool storage_init() {
  // WiFi driver requires NVS for calibration data and STA config
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
      ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_LOGW(TAG, "NVS partition truncated/new version, erasing...");
    ret = nvs_flash_erase();
    if (ret == ESP_OK) {
      ret = nvs_flash_init();
    }
  }
  if (ret != ESP_OK) {
    ESP_LOGE(TAG, "nvs_flash_init failed: %s", esp_err_to_name(ret));
    return false;
  }

#if IIZI_USE_ARDUINO_LITTLEFS
  if (!LittleFS.begin(true, IIZI_LITTLEFS_BASE_PATH, 10,
                      IIZI_LITTLEFS_PARTITION_LABEL)) {
    ESP_LOGE(TAG, "Arduino LittleFS mount/format failed (partition '%s')",
             IIZI_LITTLEFS_PARTITION_LABEL);
    return false;
  }
  ESP_LOGI(TAG,
           "LittleFS mounted via Arduino at %s (partition '%s', %u/%u bytes used)",
           IIZI_LITTLEFS_BASE_PATH, IIZI_LITTLEFS_PARTITION_LABEL,
           static_cast<unsigned>(LittleFS.usedBytes()),
           static_cast<unsigned>(LittleFS.totalBytes()));
  return true;
#else
  esp_vfs_littlefs_conf_t conf = {
      .base_path              = IIZI_LITTLEFS_BASE_PATH,
      .partition_label        = IIZI_LITTLEFS_PARTITION_LABEL,
      .format_if_mount_failed = true,
      .dont_mount             = false,
  };

  ret = esp_vfs_littlefs_register(&conf);
  if (ret != ESP_OK) {
    if (ret == ESP_FAIL) {
      ESP_LOGE(TAG, "LittleFS mount/format failed");
    } else if (ret == ESP_ERR_NOT_FOUND) {
      ESP_LOGE(TAG, "LittleFS partition '%s' not found",
               IIZI_LITTLEFS_PARTITION_LABEL);
    } else {
      ESP_LOGE(TAG, "LittleFS init failed: %s", esp_err_to_name(ret));
    }
    return false;
  }

  size_t total = 0, used = 0;
  if (esp_littlefs_info(IIZI_LITTLEFS_PARTITION_LABEL, &total, &used) ==
      ESP_OK) {
    ESP_LOGI(TAG, "LittleFS mounted at %s (partition '%s', %u/%u bytes used)",
             IIZI_LITTLEFS_BASE_PATH, IIZI_LITTLEFS_PARTITION_LABEL,
             static_cast<unsigned>(used), static_cast<unsigned>(total));
  }

  return true;
#endif
}
