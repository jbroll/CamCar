#ifndef CAMERA_SETTINGS_H
#define CAMERA_SETTINGS_H

#include <string>
#include "Camera.h"

// Runtime camera and light commands ("key,value"), and the settings among them
// that persist in NVS (XCLK, fps).
namespace CameraSettings {
void beginLight();
void handleCommand(CameraHandler& camera, const std::string& msg);
void restore(CameraHandler& camera);       // after WiFi and the camera are up
void persistScan(CameraHandler& camera);   // save an auto-tune winner, from loop()
}

#endif
