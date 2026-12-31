# iizi_wifi

Easy WiFi & captive portal manager for ESP32 (pure **ESP-IDF** with `ArduinoJson` v7).

## Features
- Pure ESP-IDF (`esp_wifi`, `esp_netif`, `esp_http_server`, lwIP captive DNS, `nvs_flash`)
- Captive portal for WiFi credentials (`/wifi`) and custom application parameters (`/params`)
- Optional firmware version & custom device info rendered on `/` and exposed via `GET /info` (JSON)
- Pre-minified & gzipped HTML/CSS/JS assets generated via `prepare_html.py`

> **Breaking Change (Pure ESP-IDF):** Arduino support (`ESPAsyncWebServer`, `LittleFS`, `String`) has been replaced with pure ESP-IDF and NVS storage. Existing devices upgrading from LittleFS-based releases will not automatically migrate old LittleFS files.

## Usage
```cpp
#include "iizi_wifi_mng.h"

static const t_iizi_device_info device_infos[] = {
    {.key = "hw", .label = "hw", .value = "rev1", .getter = nullptr},
};

extern "C" void app_main(void) {
  iizi_wifi_mng_set_version("1.0.0");
  iizi_wifi_mng_set_device_info(device_infos, 1);
  iizi_wifi_mng_init("my-device");
}
```

## Local Portal Development (Mock Server)
Edit `html/index.html`, `html/wifi.html`, `html/params.html`, or `html/common.css` and run the local mock server (no ESP32 required):
```bash
python3 scripts/dev_portal.py
# opens at http://127.0.0.1:8080 (override port via PORT=9090 python3 scripts/dev_portal.py)
```

## Build & Tests (Docker)
```bash
./docker-build.sh
docker run --rm --entrypoint pytest -v "$PWD:/workspace" iizi-wifi-builder:latest tests/
```
