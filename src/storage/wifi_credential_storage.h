#ifndef __WIFI_CREDENTIAL_STORAGE_H__
#define __WIFI_CREDENTIAL_STORAGE_H__

#include <ArduinoJson.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_WIFI_CREDENTIALS (4)
#define MAX_WIFI_SSID_LEN    (32)
#define MAX_WIFI_PASS_LEN    (64)

typedef struct {
  const char *ssid;
  const char *pass;
} t_wifi_credentials;

extern t_wifi_credentials wifi_credentials[MAX_WIFI_CREDENTIALS];

void wcs_init();
bool wcs_to_json_array(JsonArray json_array);
bool wcs_read_from_array(const JsonArray &wifi_creds);
bool wcs_save();
bool wcs_read();
uint8_t wcs_stored_credentials_count();
bool wcs_get_credential(uint8_t idx, char *ssid_out, size_t ssid_len,
                        char *pass_out, size_t pass_len);

#endif  // __WIFI_CREDENTIAL_STORAGE_H__
