#ifndef __IIZI_WEBSERVER_H__
#define __IIZI_WEBSERVER_H__

#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <esp_http_server.h>
#include <stddef.h>
#include <string>

httpd_handle_t webserver_init();
void webserver_start();
httpd_handle_t webserver_instance();

// Shared helpers for route modules
bool iizi_http_read_body(httpd_req_t *req, std::string &out,
                         size_t max_len = 4096);
esp_err_t iizi_http_send_json(httpd_req_t *req, const std::string &json);
esp_err_t iizi_http_send_status(httpd_req_t *req, const char *status,
                                const char *body = "ok");

#endif  // __IIZI_WEBSERVER_H__
