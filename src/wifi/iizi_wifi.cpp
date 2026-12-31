#define __IIZI_WIFI_C__

#include "iizi_wifi.h"

#include <atomic>

#include "Arduino.h"
#include "WiFi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "is_timer_expired.h"
#include "stdint.h"
#include "storage/wifi_credential_storage.h"
#include "task/iizi_task.h"

static std::atomic<uint32_t> s_wifi_scan_started{0};
static bool s_force_reconnect_now = false;

bool iizi_wifi_is_scanning() {
  return s_wifi_scan_started.load(std::memory_order_acquire) != 0 ||
         iizi_task_is_wifi_scan_requested();
}

void iizi_wifi_trigger_reconnect() { s_force_reconnect_now = true; }

void iizi_wifi_start_a_scan() {
  uint32_t started = millis();
  if (started == 0) ++started;
  s_wifi_scan_started.store(started, std::memory_order_release);

  Serial.println("scan start");

  WiFi.scanNetworks(
      // async
      true,
      // show hidden
      true,
      // passive=false
      false,
      // timeout per channel (300ms -> ~3-4s total scan)
      300);

  Serial.println(".. should run in the background");
}

void iizi_wifi_check_scan_results() {
  const uint32_t scan_started =
      s_wifi_scan_started.load(std::memory_order_acquire);
  // not started?
  if (scan_started == 0) return;

  // small non-blocking grace period for the scan to kick in
  if ((millis() - scan_started) < 50) return;

  const auto scan_status = WiFi.scanComplete();
  // still running?
  if (scan_status == WIFI_SCAN_RUNNING) return;

  const auto scan_done = millis();
  Serial.printf("scan %s.. took %lu ms\n",
                scan_status == WIFI_SCAN_FAILED ? "FAILED" : "DONE",
                static_cast<unsigned long>(scan_done - scan_started));
  s_wifi_scan_started.store(0, std::memory_order_release);

  // failed?
  if (scan_status == WIFI_SCAN_FAILED) return;

  // not running, nor failed.. we did it! :)
  int16_t n_networks = scan_status;
  Serial.printf("networks found %d\n", n_networks);
  if (n_networks <= 0) return;

  for (int16_t i = 0; i < n_networks; ++i) {
    // Print SSID and RSSI for each network found
    Serial.printf("%02d: %s (%d)%s\n", i + 1, WiFi.SSID(i).c_str(),
                  WiFi.RSSI(i),
                  (WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? " " : "*");
  }

  Serial.println("");
}

void iizi_wifi_check_status() {
#define CHECK_WIFI_INTERVAL            (2000)
#define WIFI_RECONNECT_THRESHOLD       (20000)
#define WIFI_RECONNECT_WAITING_TIMEOUT (15000)
#define WIFI_PORTAL_OPEN_AFTER_RETRIES (4)

  static uint32_t reconnect_count  = 0;
  static uint32_t disconnect_count = 0;
  static uint8_t wifi_cred_idx     = 0;
  static TickTimer timer(CHECK_WIFI_INTERVAL);
  static TickTimer reconnectingTimer(
      WIFI_RECONNECT_WAITING_TIMEOUT,
      millis() - WIFI_RECONNECT_WAITING_TIMEOUT - 1);

  const auto now = millis();

  if (s_force_reconnect_now) {
    s_force_reconnect_now = false;
    wifi_cred_idx         = 0;
    reconnect_count       = 0;
    disconnect_count      = WIFI_RECONNECT_THRESHOLD / CHECK_WIFI_INTERVAL;
    timer.reset(now - CHECK_WIFI_INTERVAL - 1);
    reconnectingTimer.reset(now - WIFI_RECONNECT_WAITING_TIMEOUT - 1);
    // Disconnect current STA so we immediately try the updated credentials
    WiFi.disconnect(false);
  }

  if (timer.isTicking(now)) {
    return;
  }
  timer.reset(now);

  // everything is fine?
  if (WiFi.status() == WL_CONNECTED) {
    disconnect_count = 0;
    reconnect_count  = 0;

    // auto reconnect off? but we are connected..
    if (!WiFi.getAutoReconnect()) {
      // .. enable it!
      // so if we loose the connection, WiFi will try to reconnect itself
      // .. if we are longer disconnected, our re-connect mechanism will kick in
      WiFi.setAutoReconnect(true);
    }

    return;
  }

  // .. seems like we are disconnected.. =/
  // wait some time.. maybe the auto-reconnect will get us back on!
  if (disconnect_count < WIFI_RECONNECT_THRESHOLD / CHECK_WIFI_INTERVAL) {
    ++disconnect_count;
    Serial.printf("tick.. tack.. %lu\n",
                  static_cast<unsigned long>(disconnect_count));

    return;
  }

  const auto n_wifi_creds = wcs_stored_credentials_count();
  // no creds stored? open portal if not already open
  if (n_wifi_creds == 0) {
    if (!(WiFi.getMode() & WIFI_MODE_AP)) {
      iizi_task_request_portal_open();
    }
    return;
  }

  // offline and creds stored..?
  // turn off the auto-reconnect thingy.. this will collide with a scan probably
  // we need to try it manually.. so disable auto reconnect!
  WiFi.setAutoReconnect(false);

  Serial.printf("WiFi disconnected.. mode %d\n", WiFi.getMode());

  // currently scanning? do not interrupt that! :)
  if (iizi_wifi_is_scanning()) {
    Serial.printf(".. about to SCAN, leave for now..\n");

    return;
  }

  // we will iterate over all stored creds.. giving each time to connect though!
  if (reconnectingTimer.isTicking(now)) {
    return;
  }

  // Clamp index in case credentials were removed
  wifi_cred_idx %= n_wifi_creds;

  char ssid_buf[MAX_WIFI_SSID_LEN + 1] = {};
  char pass_buf[MAX_WIFI_PASS_LEN + 1] = {};
  if (!wcs_get_credential(wifi_cred_idx, ssid_buf, sizeof(ssid_buf), pass_buf,
                          sizeof(pass_buf)) ||
      ssid_buf[0] == '\0') {
    wifi_cred_idx = 0;
    return;
  }

  Serial.printf("\tconnecting to(%d) '%s'\n", wifi_cred_idx, ssid_buf);

  // Reset STA state cleanly before re-attempting connect (required on
  // Arduino-ESP32 3.x/4.x / ESP-IDF 5+ so repeated WiFi.begin() in STA/APSTA
  // mode does not wedge).
  WiFi.disconnect(false);
  vTaskDelay(100 / portTICK_PERIOD_MS);
  WiFi.begin(ssid_buf, pass_buf);

  // reset timer
  reconnectingTimer.reset(now);

  // .. and go to the next one..
  wifi_cred_idx = (wifi_cred_idx + 1) % n_wifi_creds;

  // we got through all and are not connected yet?
  if (wifi_cred_idx == 0 && WiFi.status() != WL_CONNECTED &&
      !(WiFi.getMode() & WIFI_MODE_AP) &&
      reconnect_count >= WIFI_PORTAL_OPEN_AFTER_RETRIES) {
    Serial.println("open AP!!");
    iizi_task_request_portal_open();
  }

  ++reconnect_count;
}

void iizi_wifi_loop() {
  iizi_wifi_check_scan_results();
  iizi_wifi_check_status();
}
