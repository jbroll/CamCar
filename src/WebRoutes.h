#ifndef WEB_ROUTES_H
#define WEB_ROUTES_H

#include <ESPAsyncWebServer.h>
#include "Camera.h"

// Port-80 routes (login, /config.json, /snapshot, web UI) and the /Camera and
// /Control websockets.
namespace WebRoutes {
void begin(AsyncWebServer& server, AsyncWebSocket& wsCamera,
           AsyncWebSocket& wsControl, CameraHandler& camera);
}

#endif
