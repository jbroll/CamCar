#include "CameraSettings.h"

#include <Arduino.h>
#include <sstream>

#include "PrefEdit.h"
#include "board_config.h"

namespace CameraSettings {

void beginLight() {
  if (LIGHT_PIN >= 0) {        // some boards have no spare pin for a light
    pinMode(LIGHT_PIN, OUTPUT);
    digitalWrite(LIGHT_PIN, LOW);
  }
}

void handleCommand(CameraHandler& camera, const std::string& msg) {
  std::istringstream cs(msg);
  std::string key, value;
  std::getline(cs, key, ',');
  std::getline(cs, value, ',');
  int valueInt = atoi(value.c_str());
  if (key == "Resolution") {
    camera.setResolution((uint8_t)valueInt);  // ladder index (0..N-1)
  } else if (key == "Quality") {
    camera.setQuality((uint8_t)valueInt);      // esp_camera q (4..63)
  } else if (key == "Xclk") {
    // Xclk,<MHz> -- runtime XCLK, fractional OK (2..20). See XCLK lesson.
    // Persisted to NVS so it survives reboot (applied after WiFi joins).
    float mhz = atof(value.c_str());
    if (mhz < 2.0f)  mhz = 2.0f;
    if (mhz > 20.0f) mhz = 20.0f;
    camera.setXclkFreq((uint32_t)(mhz * 1000000.0f));
    char xbuf[8];
    snprintf(xbuf, sizeof(xbuf), "%.1f", mhz);
    PrefEdit::set("xclk", xbuf);
  } else if (key == "XclkScan") {
    camera.startScan();   // auto-tune; winner persisted in loop()
  } else if (key == "Fps") {
    // Max-fps cap. Pace the grab to a link-sustainable rate -> smooth
    // delivery instead of race/stall on a marginal link. Persisted.
    camera.setFPS((uint8_t)atoi(value.c_str()));
    char fbuf[8];
    snprintf(fbuf, sizeof(fbuf), "%u", camera.getFPS());
    PrefEdit::set("fps", fbuf);
  } else if (key == "Camera") {
    // Camera,0 -> stop (deinit, XCLK off, clears WiFi); Camera,1 -> start
    camera.setCameraEnabled(valueInt != 0);
  } else if (key == "Lock") {
    // Lock,1 -> freeze resolution (disable auto-adapt); Lock,0 -> resume
    camera.setAdaptEnabled(valueInt == 0);
  } else if (key == "Light") {
    // Light,1 -> headlight on; Light,0 -> off
    if (LIGHT_PIN >= 0) digitalWrite(LIGHT_PIN, valueInt > 0 ? HIGH : LOW);
  }
}

// Apply a persisted XCLK (set via the UI menu). Done here -- after WiFi has
// associated and the camera is up -- so a bad saved value can't harm the join;
// the camera-stop button is the recovery if it disturbs streaming.
void restore(CameraHandler& camera) {
  String savedXclk = PrefEdit::get("xclk");
  if (savedXclk.length() > 0) {
    float mhz = atof(savedXclk.c_str());
    if (mhz >= 2.0f && mhz <= 20.0f) {
      uint32_t hz = (uint32_t)(mhz * 1000000.0f);
      if (hz == camera.getXclkFreq()) {
        // Already at the saved clock (e.g. the 8 MHz boot default): a
        // deinit/re-init cycle here only risks a flaky sensor probe
        // (observed 0x106) for zero benefit, so skip it.
        Serial.printf("Saved XCLK %s MHz already active; skipping re-init\n", savedXclk.c_str());
      } else {
        camera.setXclkFreq(hz);
        Serial.printf("Applied saved XCLK: %s MHz\n", savedXclk.c_str());
      }
    }
  }
  String savedFps = PrefEdit::get("fps");   // persisted max-fps cap
  if (savedFps.length() > 0) {
    int n = atoi(savedFps.c_str());
    if (n >= 1 && n <= 30) camera.setFPS((uint8_t)n);
  }
}

void persistScan(CameraHandler& camera) {
  if (!camera.consumeScanDone()) return;
  char xbuf[8];
  snprintf(xbuf, sizeof(xbuf), "%.1f", camera.getXclkFreq() / 1000000.0f);
  PrefEdit::set("xclk", xbuf);
  Serial.printf("[scan] persisted XCLK %s MHz\n", xbuf);
}

}  // namespace CameraSettings
