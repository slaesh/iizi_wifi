# Changelog

## [0.1.3](https://github.com/slaesh/iizi_wifi/compare/v0.1.2...v0.1.3) (2027-01-01)


### Features

* add pure Arduino framework support via LittleFS fallback ([#13](https://github.com/slaesh/iizi_wifi/issues/13)) ([eb0e8e1](https://github.com/slaesh/iizi_wifi/commit/eb0e8e1d7ea15fc97fd836e030be6511359b5f50))

## [0.1.2](https://github.com/slaesh/iizi_wifi/compare/v0.1.1...v0.1.2) (2027-01-01)


### Bug Fixes

* **pkg:** exclude managed_components from PlatformIO package ([#11](https://github.com/slaesh/iizi_wifi/issues/11)) ([e597fed](https://github.com/slaesh/iizi_wifi/commit/e597fed78ebe9d285ac8512ada3a34bc3153cb12))

## [0.1.1](https://github.com/slaesh/iizi_wifi/compare/v0.1.0...v0.1.1) (2027-01-01)


### Features

* add dynamic page titles and opt-in HTTP OTA module ([#8](https://github.com/slaesh/iizi_wifi/issues/8)) ([ac1c8d3](https://github.com/slaesh/iizi_wifi/commit/ac1c8d31bd27c2568aee721d421d741afdfdaa29))


### Bug Fixes

* **ota:** add ARDUINO header guard before esp_http_server.h ([#10](https://github.com/slaesh/iizi_wifi/issues/10)) ([e38ad73](https://github.com/slaesh/iizi_wifi/commit/e38ad7331657a2175ba134539697a621702aad2e))

## [0.1.0](https://github.com/slaesh/iizi_wifi/compare/v0.0.18...v0.1.0) (2026-12-31)


### ⚠ BREAKING CHANGES

* framework changed from arduino to espidf, iizi_wifi_mng_init() takes const char * instead of String, iizi_wifi_mng_webserver_instance() returns httpd_handle_t instead of AsyncWebServer *, and ArduinoJson is upgraded from v6 to v7.

### Features

* pure ESP-IDF port + ArduinoJson v7 + LittleFS ([c160ea2](https://github.com/slaesh/iizi_wifi/commit/c160ea266d57aef29074af26e417e20f84959cc4))

## [0.0.18](https://github.com/slaesh/iizi_wifi/compare/v0.0.17...v0.0.18) (2026-12-31)


### Bug Fixes

* harden storage, WiFi reconnect, thread-safety, security, and portal UX ([#4](https://github.com/slaesh/iizi_wifi/issues/4)) ([7455932](https://github.com/slaesh/iizi_wifi/commit/7455932f4ccb78d08735177154c47336cbcea253))

## [0.0.17](https://github.com/slaesh/iizi_wifi/compare/v0.0.16...v0.0.17) (2026-12-08)


### Bug Fixes

* stabilize WiFi reconnect on ESP-IDF 5/6 and guard webserver start ([a2365fa](https://github.com/slaesh/iizi_wifi/commit/a2365faa78a294df8f18bbca38a1a7b8214ab269))

## [0.0.16](https://github.com/slaesh/iizi_wifi/compare/v0.0.15...v0.0.16) (2026-12-02)


### Features

* add connected wifi info ([da4dc1f](https://github.com/slaesh/iizi_wifi/commit/da4dc1f76fcfea146588e60a6fef2499c83cee28))
* add device info API, /info endpoint, portal cleanup, gzip assets, and tests ([0414004](https://github.com/slaesh/iizi_wifi/commit/04140049667c5c35aea6e97a0f05667a30060456))
* allow opting out of /info route via IIZI_DISABLE_INFO_ROUTE ([4b7677a](https://github.com/slaesh/iizi_wifi/commit/4b7677af7b89604ffde32bbbe363e0bab1a0c0d0))
* close if close is requested ([3f56e6e](https://github.com/slaesh/iizi_wifi/commit/3f56e6e176ebc11f4e88dec81b8b380738e40723))
* device info API, /info endpoint, portal cleanup & gzip assets ([27297a3](https://github.com/slaesh/iizi_wifi/commit/27297a300ada3ba22ab44e596feb7aaaa3a59053))
* export function to start the webserver ([2d9bc56](https://github.com/slaesh/iizi_wifi/commit/2d9bc56dda36a15bd53b506461edcd1c886e251b))
* export open portal function ([256b47a](https://github.com/slaesh/iizi_wifi/commit/256b47a00ff2b2d839459c1d3af59d5adab5e62f))


### Bug Fixes

* btn disabled ([555bd37](https://github.com/slaesh/iizi_wifi/commit/555bd37ffc9220fe67c0704dd3ec43c4070d5483))
* do an actual scan ([6a7e00e](https://github.com/slaesh/iizi_wifi/commit/6a7e00eee28553ccf308fa84e7c2c59288790259))
* return pointer ([812d72c](https://github.com/slaesh/iizi_wifi/commit/812d72cac389a30ff0303878714c36631f584eb0))
* strip query string in mock dev portal routing ([483941f](https://github.com/slaesh/iizi_wifi/commit/483941fdd9e0ef2e7a3e85832309f82d3c03fb66))


### Documentation

* update README with usage, mock portal, and docker build ([66badc3](https://github.com/slaesh/iizi_wifi/commit/66badc35d5471caa334e85629e7490c57777254a))
