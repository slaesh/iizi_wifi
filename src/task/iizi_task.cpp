
#include "iizi_task.h"

#include <atomic>

#include "../portal/iizi_portal.h"
#include "../storage/wifi_credential_storage.h"
#include "../wifi/iizi_wifi.h"
#include "WiFi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "is_timer_expired.h"

static std::atomic<bool> s_portal_should_open{false};
static std::atomic<uint32_t> s_portal_open_timeout_ms{0};
static std::atomic<bool> s_portal_should_close{false};
static std::atomic<bool> s_wifi_should_start_scan{false};
static std::atomic<bool> s_wifi_should_reconnect{false};
static std::atomic<bool> s_device_should_reset{false};

static uint32_t s_active_portal_timeout_ms = 0;
static uint32_t s_portal_opened_at_ms      = 0;

void iizi_task_request_portal_open(uint32_t timeout_ms) {
  s_portal_open_timeout_ms.store(timeout_ms, std::memory_order_relaxed);
  s_portal_should_open.store(true, std::memory_order_release);
}

void iizi_task_request_portal_close() {
  s_portal_should_close.store(true, std::memory_order_release);
}

void iizi_task_request_wifi_scan() {
  s_wifi_should_start_scan.store(true, std::memory_order_release);
}

void iizi_task_request_wifi_reconnect() {
  s_wifi_should_reconnect.store(true, std::memory_order_release);
}

void iizi_task_request_device_reset() {
  s_device_should_reset.store(true, std::memory_order_release);
}

bool iizi_task_is_wifi_scan_requested() {
  return s_wifi_should_start_scan.load(std::memory_order_acquire);
}

static void handle_portal_close_request() {
  // no creds stored yet? leave it open no matter what! =)
  if (wcs_stored_credentials_count() <= 0) return;

  s_active_portal_timeout_ms = 0;
  vTaskDelay(150 / portTICK_PERIOD_MS);
  iizi_portal_close();
}

static void check_portal_not_used() {
  static TickTimer close_ap_timer = TickTimer(60000);
  const auto now                  = millis();

  // portal closed? nothing to do here..
  if (!iizi_portal_is_open()) {
    s_active_portal_timeout_ms = 0;
    close_ap_timer.reset(now);
    return;
  }

  // clients connected? reset timer and leave for now!
  if (iizi_portal_clients_connected() > 0) {
    close_ap_timer.reset(now);
    if (s_active_portal_timeout_ms > 0) {
      s_portal_opened_at_ms = now;
    }
    return;
  }

  // no creds stored yet?
  if (wcs_stored_credentials_count() <= 0) {
    close_ap_timer.reset(now);
    return;
  }

  // Explicit portal timeout requested via iizi_wifi_mng_open_portal(timeout)
  if (s_active_portal_timeout_ms > 0) {
    if ((now - s_portal_opened_at_ms) >= s_active_portal_timeout_ms) {
      Serial.println("portal timeout expired, closing AP");
      s_active_portal_timeout_ms = 0;
      s_portal_should_close.store(true, std::memory_order_release);
    }
    return;
  }

  // WiFi not connected? reset timer and leave..
  if (WiFi.status() != WL_CONNECTED) {
    close_ap_timer.reset(now);
    return;
  }

  // timer still ticking?
  if (close_ap_timer.isTicking(now)) return;
  close_ap_timer.reset(now);

  Serial.println("time to close the AP.. ;)");

  // AP open, no one connected, WiFi status seems fine
  // .. and our timer is expired?
  // => lets close the portal
  s_portal_should_close.store(true, std::memory_order_release);
}

static void iizi_task(void *_) {
  if (wcs_stored_credentials_count() == 0) {
    iizi_portal_open();
  }

  for (;;) {
    vTaskDelay(10 / portTICK_PERIOD_MS);

    if (s_wifi_should_reconnect.exchange(false, std::memory_order_acq_rel)) {
      iizi_wifi_trigger_reconnect();
    }

    iizi_wifi_loop();
    check_portal_not_used();

    if (s_portal_should_close.exchange(false, std::memory_order_acq_rel)) {
      handle_portal_close_request();
    }

    if (s_wifi_should_start_scan.exchange(false, std::memory_order_acq_rel)) {
      iizi_wifi_start_a_scan();
    }

    if (s_portal_should_open.exchange(false, std::memory_order_acq_rel)) {
      const uint32_t timeout =
          s_portal_open_timeout_ms.load(std::memory_order_relaxed);
      s_active_portal_timeout_ms = timeout;
      s_portal_opened_at_ms      = millis();
      iizi_portal_open(timeout);
    }

    if (s_device_should_reset.exchange(false, std::memory_order_acq_rel)) {
      vTaskDelay(200 / portTICK_PERIOD_MS);
      ESP.restart();
    }
  }
}

static std::atomic<bool> s_task_created{false};

void iizi_create_task() {
  if (s_task_created.exchange(true, std::memory_order_acq_rel)) return;
  xTaskCreate(iizi_task, "iizi", 1024 * 6, NULL, 1, NULL);
}
