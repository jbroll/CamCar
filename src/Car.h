#ifndef CAR_H
#define CAR_H

#include <ESPAsyncWebServer.h>
#include <string>

// Car-only hardware: tank motors, pan/tilt servos, battery sense, and their
// calibration. Compiled only when HAS_CAR is set (PROFILE=car).
namespace Car {
void begin();
void loadCalibration();                      // at boot and after each /config save
void safeStop();                             // motors off, servos centred
bool handleCommand(const std::string& msg);  // "tank <x> <y>" / "camr <x> <y>"
String calibrationJson();                    // JSON members, no braces
void batteryTick(AsyncWebSocket& ws);        // "bat <V> <%>" text frame every 2 s
}

#endif
