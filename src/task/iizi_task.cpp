#include "iizi_task.h"

#include <atomic>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "../ota/iizi_ota.h"
#include "../portal/iizi_portal.h"
#include "../storage/wifi_credential_storage.h"
#include "../wifi/iizi_wifi.h"

static const char *TAG = "iizi_task";

static std::atomic<bool> s_portal_should_open{false};
static std::atomic<uint32_t> s_portal_open_timeout_ms{0};
static std::atomic<bool> s_portal_should_close{false};
static std::atomic<bool> s_wifi_should_start_scan{false};
static std::atomic<bool> s_wifi_should_reconnect{false};
static std::atomic<bool> s_device_should_reset{false};

static uint32_t s_active_portal_timeout_ms = 0;
static uint32_t s_portal_opened_at_ms      = 0;

static uint32_t now_ms() {
  return static_cast<uint32_t>(esp_timer_get_time() / 1000ULL);
}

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
  if (wcs_stored_credentials_count() <= 0) return;

  s_active_portal_timeout_ms = 0;
  vTaskDelay(150 / portTICK_PERIOD_MS);
  iizi_portal_close();
}

static void check_portal_not_used() {
  constexpr uint32_t CLOSE_AP_IDLE_MS = 60000;
  static uint32_t last_active_ms      = 0;
  const uint32_t now                  = now_ms();

  if (!iizi_portal_is_open()) {
    s_active_portal_timeout_ms = 0;
    last_active_ms             = now;
    return;
  }

  if (iizi_portal_clients_connected() > 0) {
    last_active_ms = now;
    if (s_active_portal_timeout_ms > 0) {
      s_portal_opened_at_ms = now;
    }
    return;
  }

  if (wcs_stored_credentials_count() <= 0) {
    last_active_ms = now;
    return;
  }

  if (s_active_portal_timeout_ms > 0) {
    if ((now - s_portal_opened_at_ms) >= s_active_portal_timeout_ms) {
      ESP_LOGI(TAG, "portal timeout expired, closing AP");
      s_active_portal_timeout_ms = 0;
      s_portal_should_close.store(true, std::memory_order_release);
    }
    return;
  }

  if (!iizi_wifi_is_connected()) {
    last_active_ms = now;
    return;
  }

  if ((now - last_active_ms) < CLOSE_AP_IDLE_MS) return;
  last_active_ms = now;

  ESP_LOGI(TAG, "closing idle AP");
  s_portal_should_close.store(true, std::memory_order_release);
}

static void iizi_task(void * /*arg*/) {
  if (wcs_stored_credentials_count() == 0) {
    iizi_portal_open();
  }

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(10));

    if (s_wifi_should_reconnect.exchange(false, std::memory_order_acq_rel)) {
      iizi_wifi_trigger_reconnect();
    }

    iizi_wifi_loop();
#ifdef IIZI_ENABLE_OTA
    iizi_ota_loop();
#endif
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
      s_portal_opened_at_ms      = now_ms();
      iizi_portal_open(timeout);
    }

    if (s_device_should_reset.exchange(false, std::memory_order_acq_rel)) {
      vTaskDelay(pdMS_TO_TICKS(200));
      esp_restart();
    }
  }
}

static std::atomic<bool> s_task_created{false};

void iizi_create_task() {
  if (s_task_created.exchange(true, std::memory_order_acq_rel)) return;
  xTaskCreate(iizi_task, "iizi", 1024 * 6, nullptr, 1, nullptr);
}
