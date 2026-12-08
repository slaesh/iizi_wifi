#ifndef __IIZI_WEBSERVER_H__
#define __IIZI_WEBSERVER_H__

#include "ESPAsyncWebServer.h"

AsyncWebServer *webserver_init();
void webserver_start();
AsyncWebServer *webserver_instance();

#endif  // __IIZI_WEBSERVER_H__
