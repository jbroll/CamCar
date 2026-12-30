#ifndef PRESENCE_H
#define PRESENCE_H

#include <ESPAsyncWebServer.h>
#include "../Camera.h"

// Watches the camera and the WiFi signal and reports whether someone is in the
// room. Compiled only when HAS_PRESENCE is set (PROFILE=presence).
namespace Presence {
void route(AsyncWebServer& server);     // GET /presence
void begin(CameraHandler& camera);      // after WiFi and the camera are up
void loadSettings();                    // at boot and after each /config save
String settingsJson();                  // JSON members, no braces
void tick(AsyncWebSocket& ws);          // "presence <json>" text frame
}

#endif
