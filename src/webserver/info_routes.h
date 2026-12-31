#ifndef __INFO_ROUTES_H__
#define __INFO_ROUTES_H__

#include <ESPAsyncWebServer.h>
#include <WString.h>

void info_routes_add(AsyncWebServer &webserver);
String iizi_escape_html(const String &input);
String iizi_render_device_info_html();

#endif  // __INFO_ROUTES_H__
