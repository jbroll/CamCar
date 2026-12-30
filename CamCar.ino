#include <Arduino.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>

#include "src/gen/profile.h"
#include "src/gen/secrets.h"
#include "src/Prefs.h"
#include "src/board_config.h"

#include "src/Camera.h"
#include "src/CameraSettings.h"
#include "src/Car.h"
#include "src/MjpegStreamServer.h"
#include "src/OtaWeb.h"
#include "src/PrefEdit.h"
#include "src/RtspStreamServer.h"
#include "src/WebRoutes.h"
#include "src/WifiLink.h"
#include "src/presence/Presence.h"

AsyncWebServer server(80);
AsyncWebSocket wsCamera("/Camera");
AsyncWebSocket wsControl("/Control");

CameraHandler camera(wsCamera);

// Streaming servers, each on its own port + FreeRTOS task, consuming the single
// producer's frames (see StreamServer.h). HTTP-MJPEG on :81, RTSP on :554.
MjpegStreamServer mjpegServer(camera, 81);
RtspStreamServer  rtspServer(camera, 554);

void setup(void) {
#if HAS_CAR
  Car::begin();
#endif
  CameraSettings::beginLight();
  Serial.begin(115200);
  delay(1000);
  Serial.printf("BEGIN\n");

  pinMode(STATUS_LED, OUTPUT);

  Serial.println("\n\nCamCar starting, profile " PROFILE_NAME);
  Serial.printf("Free Heap: %d bytes\n", ESP.getFreeHeap());
  Serial.printf("Flash Size: %d bytes\n", ESP.getFlashChipSize());

  WifiLink::begin();

  PrefEdit::begin(&server, "/config", configParams);
#if HAS_CAR
  Car::loadCalibration();
#endif
#if HAS_PRESENCE
  Presence::loadSettings();
#endif

  if (PrefEdit::get("device_pass").length() == 0)
    PrefEdit::set("device_pass", DEVICE_PASSWORD_DEFAULT);
  OtaWeb::begin(&server, &camera);
  WebRoutes::begin(server, wsCamera, wsControl, camera);

  // Pacing cap is just a high ceiling -- the camera clock (XCLK, via the
  // blocking grab) is the real pacer, so fps follows the selected XCLK.
  camera.setFPS(CameraHandler::MAX_FPS);

  server.begin();
  Serial.println("HTTP server started");

  if (!camera.begin()) {
    Serial.println("Camera initialization failed!");
    return;
  }

  // Start the streaming servers now that WiFi + camera are up. Each runs on its
  // own task and consumes the producer's frames; neither grabs the camera.
  mjpegServer.begin();
  Serial.println("MJPEG stream server started on :81");
  rtspServer.begin();
  Serial.println("RTSP stream server started on :554 (rtsp://<host>:554/mjpeg/1)");

  CameraSettings::restore(camera);
#if HAS_PRESENCE
  Presence::begin(camera);
#endif
}

void loop() {
  PrefEdit::loop();
#if HAS_CAR
  if (PrefEdit::consumeChanged()) Car::loadCalibration();   // apply edits live
#endif
#if HAS_PRESENCE
  if (PrefEdit::consumeChanged()) Presence::loadSettings();
  Presence::tick(wsCamera);
#endif
  OtaWeb::loop();
  WifiLink::loop();

  wsCamera.cleanupClients();
  wsControl.cleanupClients();

  camera.scanTick();                       // advance an auto-tune scan, if running
  CameraSettings::persistScan(camera);

#if HAS_CAR
  Car::batteryTick(wsCamera);
#endif

  if ( !camera.sendFrame() ) {
      delay(1);
  }
}
