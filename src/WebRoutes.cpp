#include "WebRoutes.h"

#include <string>

#include "CameraSettings.h"
#include "Car.h"
#include "PrefEdit.h"
#include "WebHandler.h"
#include "WifiLink.h"
#include "gen/profile.h"
#include "presence/Presence.h"

namespace WebRoutes {

static void onControlEvent(CameraHandler& camera, AsyncWebSocketClient* client,
                           AwsEventType type, void* arg, uint8_t* data, size_t len) {
  if (type == WS_EVT_CONNECT) {
    Serial.printf("WebSocket client #%u connected from %s\n", client->id(), client->remoteIP().toString().c_str());
  } else if (type == WS_EVT_DISCONNECT) {
    Serial.printf("WebSocket client #%u disconnected\n", client->id());
#if HAS_CAR
    Car::safeStop();
#endif
  } else if (type == WS_EVT_DATA) {
    AwsFrameInfo* info = (AwsFrameInfo*)arg;
    if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) return;
    std::string msg((char*)data, len);
#if HAS_CAR
    if (Car::handleCommand(msg)) return;
#endif
    CameraSettings::handleCommand(camera, msg);
  }
}

static void onCameraEvent(CameraHandler& camera, AsyncWebSocketClient* client, AwsEventType type) {
  if (type == WS_EVT_CONNECT) {
    Serial.printf("WebSocket client #%u connected from %s\n",
                  client->id(), client->remoteIP().toString().c_str());
    camera.setClientId(client->id());
  } else if (type == WS_EVT_DISCONNECT) {
    Serial.printf("WebSocket client #%u disconnected\n", client->id());
    camera.clearClientId();
  }
}

void begin(AsyncWebServer& server, AsyncWebSocket& wsCamera,
           AsyncWebSocket& wsControl, CameraHandler& camera) {
  // Login: a correct device password sets the camcar_auth cookie that gates the
  // whole port-80 app (UI, websockets, config, OTA, snapshot). The :81 MJPEG and
  // :554 RTSP servers gate the same password via HTTP/RTSP Basic auth (blank or
  // "camcar" username), so NVR/Motion clients authenticate with it too.
  server.on("/login", HTTP_POST, [](AsyncWebServerRequest* request) {
    String pass = request->hasParam("password", true)
                  ? request->getParam("password", true)->value() : String();
    bool ok = pass.length() && pass == PrefEdit::get("device_pass", "camcar");
    AsyncWebServerResponse* resp = request->beginResponse(303);
    resp->addHeader("Location", ok ? "/" : "/?e=1");
    if (ok) {
      resp->addHeader("Set-Cookie",
        "camcar_auth=" + pass + "; Path=/; Max-Age=31536000; HttpOnly; SameSite=Lax");
    }
    request->send(resp);
  });

  server.on("/config.json", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (!PrefEdit::checkAuth(request)) { request->send(401); return; }
    String json = "{\"profile\":\"" PROFILE_NAME "\",";
    json += "\"hostname\":\"" + PrefEdit::get("hostname") + "\",";
    json += "\"hostname_effective\":\"" + WifiLink::hostname() + "\",";
    json += "\"ssid\":\"" + PrefEdit::get("ssid") + "\"";
#if HAS_CAR
    json += "," + Car::calibrationJson();
#endif
#if HAS_PRESENCE
    json += "," + Presence::settingsJson();
#endif
    json += "}";
    AsyncWebServerResponse* resp = request->beginResponse(200, "application/json", json);
    resp->addHeader("Cache-Control", "no-store");
    request->send(resp);
  });

  // High-res still: GET /snapshot?res=<index>[&download=1]. Pauses the stream,
  // captures one frame at the requested size, then resumes.
  server.on("/snapshot", HTTP_GET, [&camera](AsyncWebServerRequest* request) {
    if (!PrefEdit::checkAuth(request)) { request->send(401); return; }
    uint8_t idx = 0;
    if (request->hasParam("res")) {
      idx = (uint8_t)request->getParam("res")->value().toInt();
    }
    bool download = request->hasParam("download");
    camera_fb_t* fb = camera.captureSnapshot(idx);
    if (!fb) {
      request->send(503, "text/plain", "snapshot capture failed");
      return;
    }
    size_t len = fb->len;
    AsyncWebServerResponse* response = request->beginResponse("image/jpeg", len,
      [fb, len](uint8_t* buffer, size_t maxLen, size_t index) -> size_t {
        size_t remaining = len - index;
        size_t n = remaining < maxLen ? remaining : maxLen;
        memcpy(buffer, fb->buf + index, n);
        if (index + n >= len) {
          esp_camera_fb_return(fb);  // free after the final chunk is sent
        }
        return n;
      });
    response->addHeader("Cache-Control", "no-store");
    if (download) {
      response->addHeader("Content-Disposition", "attachment; filename=snapshot.jpg");
    }
    request->send(response);
  });

#if HAS_PRESENCE
  Presence::route(server);
#endif
  WebHandler::begin(server);

  AwsHandshakeHandler gate = [](AsyncWebServerRequest* r) { return PrefEdit::checkAuth(r); };
  wsCamera.onEvent([&camera](AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type,
                             void*, uint8_t*, size_t) {
    onCameraEvent(camera, client, type);
  });
  wsCamera.handleHandshake(gate);
  server.addHandler(&wsCamera);

  wsControl.onEvent([&camera](AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type,
                              void* arg, uint8_t* data, size_t len) {
    onControlEvent(camera, client, type, arg, data, len);
  });
  wsControl.handleHandshake(gate);
  server.addHandler(&wsControl);
}

}  // namespace WebRoutes
