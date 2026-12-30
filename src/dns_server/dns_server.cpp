#include "dns_server.h"

#include <atomic>
#include <errno.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <lwip/sockets.h>
#include <string.h>

static const char *TAG = "iizi_dns";

static std::atomic<bool> s_dns_running{false};
static int s_dns_sock                   = -1;
static SemaphoreHandle_t s_dns_done_sem = nullptr;
static uint32_t s_ap_ip_net             = 0;

struct __attribute__((packed)) DnsHeader {
  uint16_t id;
  uint16_t flags;
  uint16_t qdcount;
  uint16_t ancount;
  uint16_t nscount;
  uint16_t arcount;
};

static void dns_server_task(void * /*arg*/) {
  uint8_t rx_buf[512];
  uint8_t tx_buf[512];
  struct sockaddr_in client_addr = {};

  while (s_dns_running.load(std::memory_order_acquire)) {
    socklen_t addr_len = sizeof(client_addr);
    const int len = recvfrom(s_dns_sock, rx_buf, sizeof(rx_buf), 0,
                             reinterpret_cast<struct sockaddr *>(&client_addr),
                             &addr_len);
    if (len < 0) {
      if (!s_dns_running.load(std::memory_order_acquire)) break;
      continue;
    }
    if (len < static_cast<int>(sizeof(DnsHeader))) continue;

    const auto *req_hdr   = reinterpret_cast<const DnsHeader *>(rx_buf);
    const uint16_t flags  = ntohs(req_hdr->flags);
    const uint16_t qcount = ntohs(req_hdr->qdcount);
    // Ignore responses (QR=1) and empty queries to prevent reflection/loops.
    if ((flags & 0x8000) != 0 || qcount == 0) continue;

    // Locate end of QNAME + QTYPE(2) + QCLASS(2)
    size_t pos = sizeof(DnsHeader);
    while (pos < static_cast<size_t>(len) && rx_buf[pos] != 0) {
      const uint8_t label_len = rx_buf[pos];
      if ((label_len & 0xC0) != 0) {
        pos += 2;
        goto parsed;
      }
      pos += 1 + label_len;
    }
    if (pos >= static_cast<size_t>(len)) continue;
    pos += 1;  // null terminator
  parsed:
    if (pos + 4 > static_cast<size_t>(len)) continue;
    const uint16_t qtype  = static_cast<uint16_t>((rx_buf[pos] << 8) | rx_buf[pos + 1]);
    const uint16_t qclass = static_cast<uint16_t>((rx_buf[pos + 2] << 8) | rx_buf[pos + 3]);
    const size_t query_end = pos + 4;

    const bool want_a_record =
        (qclass == 1) && (qtype == 1 /* A */ || qtype == 255 /* ANY */);
    const size_t resp_extra = want_a_record ? 16 : 0;
    if (query_end + resp_extra > sizeof(tx_buf)) continue;

    memcpy(tx_buf, rx_buf, query_end);
    auto *hdr    = reinterpret_cast<DnsHeader *>(tx_buf);
    hdr->flags   = htons(0x8180);  // QR=1, RD=1, RA=1, NOERROR
    hdr->qdcount = htons(1);
    hdr->ancount = htons(want_a_record ? 1 : 0);
    hdr->nscount = 0;
    hdr->arcount = 0;

    if (want_a_record) {
      // Answer: compression pointer to QNAME (0xC00C), TYPE A, CLASS IN, TTL 60, RDLENGTH 4, IP
      uint8_t *ans = tx_buf + query_end;
      ans[0]       = 0xC0;
      ans[1]       = 0x0C;
      ans[2]       = 0x00;
      ans[3]       = 0x01;  // TYPE A
      ans[4]       = 0x00;
      ans[5]       = 0x01;  // CLASS IN
      ans[6]       = 0x00;
      ans[7]       = 0x00;
      ans[8]       = 0x00;
      ans[9]       = 0x3C;  // TTL 60s
      ans[10]      = 0x00;
      ans[11]      = 0x04;  // RDLENGTH 4
      memcpy(ans + 12, &s_ap_ip_net, 4);
    }

    sendto(s_dns_sock, tx_buf, query_end + resp_extra, 0,
           reinterpret_cast<struct sockaddr *>(&client_addr), addr_len);
  }

  // Own socket teardown inside the task to avoid lwIP concurrent close() UB.
  if (s_dns_sock >= 0) {
    close(s_dns_sock);
    s_dns_sock = -1;
  }
  if (s_dns_done_sem != nullptr) {
    xSemaphoreGive(s_dns_done_sem);
  }
  vTaskDelete(nullptr);
}

bool dns_server_init() {
  dns_server_stop();

  if (s_dns_done_sem == nullptr) {
    s_dns_done_sem = xSemaphoreCreateBinary();
    if (s_dns_done_sem == nullptr) {
      ESP_LOGE(TAG, "failed to create DNS done semaphore");
      return false;
    }
  } else {
    xSemaphoreTake(s_dns_done_sem, 0);
  }

  esp_netif_t *ap_netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
  if (ap_netif == nullptr) {
    ESP_LOGE(TAG, "AP netif not found");
    return false;
  }

  esp_netif_ip_info_t ip_info = {};
  if (esp_netif_get_ip_info(ap_netif, &ip_info) != ESP_OK) {
    ESP_LOGE(TAG, "failed to get AP IP");
    return false;
  }
  s_ap_ip_net = ip_info.ip.addr;

  s_dns_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
  if (s_dns_sock < 0) {
    ESP_LOGE(TAG, "socket() failed: errno=%d", errno);
    return false;
  }

  struct timeval tv = {.tv_sec = 0, .tv_usec = 250000};
  setsockopt(s_dns_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  struct sockaddr_in bind_addr = {};
  bind_addr.sin_family         = AF_INET;
  bind_addr.sin_port           = htons(53);
  bind_addr.sin_addr.s_addr    = htonl(INADDR_ANY);

  if (bind(s_dns_sock, reinterpret_cast<struct sockaddr *>(&bind_addr),
           sizeof(bind_addr)) < 0) {
    ESP_LOGE(TAG, "bind(53) failed: errno=%d", errno);
    close(s_dns_sock);
    s_dns_sock = -1;
    return false;
  }

  s_dns_running.store(true, std::memory_order_release);
  if (xTaskCreate(dns_server_task, "iizi_dns", 4096, nullptr, 1, nullptr) !=
      pdPASS) {
    ESP_LOGE(TAG, "failed to create DNS task");
    s_dns_running.store(false, std::memory_order_release);
    close(s_dns_sock);
    s_dns_sock = -1;
    return false;
  }

  ESP_LOGI(TAG, "captive DNS server started on port 53");
  return true;
}

void dns_server_stop() {
  if (!s_dns_running.exchange(false, std::memory_order_acq_rel)) {
    return;
  }
  if (s_dns_done_sem != nullptr) {
    xSemaphoreTake(s_dns_done_sem, pdMS_TO_TICKS(1500));
  }
  ESP_LOGI(TAG, "captive DNS server stopped");
}
