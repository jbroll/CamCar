#include "gen/profile.h"
#if HAS_CAR

#include "Car.h"

#include <Arduino.h>
#include <ESP32Servo.h>
#include <sstream>

#include "PrefEdit.h"
#include "board_config.h"

namespace Car {

static Servo panServo;
static Servo tiltServo;

const int PWMFreq = 1000; /* 1 KHz */
const int PWMResolution = 8;

// Battery sense (only where BATTERY_PIN >= 0; S3 only). Wire battery+ through a
// resistor divider into BATTERY_PIN. ADJUST THESE to your divider and pack:
//   BATTERY_DIVIDER = (R1 + R2) / R2   (e.g. 200k/100k -> Vbat = Vadc * 3.0)
//   keep Vadc under ~3.0V at full charge.
const float BATTERY_DIVIDER = 3.0f;   // 200k(top)/100k(bottom)
const float BATTERY_VMIN    = 6.0f;   // 0%  (2S LiPo empty)
const float BATTERY_VMAX    = 8.4f;   // 100% (2S LiPo full)

// ---- Drive/camera calibration (NVS-backed; see Prefs.h). Defaults = no-op. ----
struct DriveCal {
  bool motSwap = false, motInvL = false, motInvR = false;
  int  lMin = 0, lMax = 255, rMin = 0, rMax = 255;     // per-motor PWM floor/cap
  bool camSwap = false, panInv = false, tiltInv = false;
  int  panMin = 0, panMax = 180, tiltMin = 0, tiltMax = 180;  // servo travel (deg)
};
static DriveCal gCal;

static bool prefBool(const char* k) { return PrefEdit::get(k, "0") == "1"; }
static int  prefInt(const char* k, int def, int lo, int hi) {
  return constrain((int)PrefEdit::get(k, String(def)).toInt(), lo, hi);
}

void loadCalibration() {
  PrefEdit::initStorage();   // idempotent; safe regardless of call order
  gCal.motSwap = prefBool("mot_swap");
  gCal.motInvL = prefBool("mot_inv_l");
  gCal.motInvR = prefBool("mot_inv_r");
  gCal.lMin = prefInt("mot_l_min",   0, 0, 255);
  gCal.lMax = prefInt("mot_l_max", 255, 0, 255);
  gCal.rMin = prefInt("mot_r_min",   0, 0, 255);
  gCal.rMax = prefInt("mot_r_max", 255, 0, 255);
  gCal.camSwap = prefBool("cam_swap");
  gCal.panInv  = prefBool("pan_inv");
  gCal.tiltInv = prefBool("tilt_inv");
  gCal.panMin  = prefInt("pan_min",    0, 0, 180);
  gCal.panMax  = prefInt("pan_max",  180, 0, 180);
  gCal.tiltMin = prefInt("tilt_min",   0, 0, 180);
  gCal.tiltMax = prefInt("tilt_max", 180, 0, 180);
}

// Sign-magnitude drive for one motor: speed -100..100 via PWM on its two input
// pins (the H-bridge enable is tied high). PWM the input matching the direction
// and hold the other low -- independent proportional speed, no separate enable.
// Duty scales abs(speed) into the motor's [pwmMin,pwmMax]: pwmMin overcomes
// stiction, pwmMax caps top speed.
static void driveMotor(int in1Pin, int in2Pin, int speed, int pwmMin, int pwmMax) {
  speed = constrain(speed, -100, 100);
  int duty = (speed == 0) ? 0 : constrain(map(abs(speed), 0, 100, pwmMin, pwmMax), 0, 255);
  if (speed > 0) {
    ledcWrite(in1Pin, duty);
    ledcWrite(in2Pin, 0);
  } else if (speed < 0) {
    ledcWrite(in1Pin, 0);
    ledcWrite(in2Pin, duty);
  } else {
    ledcWrite(in1Pin, 0);
    ledcWrite(in2Pin, 0);
  }
}

// Arcade/tank mix: y = throttle, x = turn (both -100..100). Proportional
// differential steering, then calibration: swap routes the mix to the other
// physical motor; invert reverses each physical motor's direction.
static void tankDrive(int x, int y) {
  int left  = constrain(y + x, -100, 100);
  int right = constrain(y - x, -100, 100);
  if (gCal.motSwap) { int t = left; left = right; right = t; }
  if (gCal.motInvL) left  = -left;
  if (gCal.motInvR) right = -right;
  driveMotor(LEFT_MOTOR_IN1,  LEFT_MOTOR_IN2,  left,  gCal.lMin, gCal.lMax);
  driveMotor(RIGHT_MOTOR_IN1, RIGHT_MOTOR_IN2, right, gCal.rMin, gCal.rMax);
}

// Camera pan/tilt: x/y in -100..100, calibrated -- swap axes, invert each, then
// map into the per-servo travel limits (default 0..180, 90 = centre).
static void cameraControl(int x, int y) {
  if (gCal.camSwap) { int t = x; x = y; y = t; }
  if (gCal.panInv)  x = -x;
  if (gCal.tiltInv) y = -y;
  panServo.write (map(x, -100, 100, gCal.panMin,  gCal.panMax));
  tiltServo.write(map(y, -100, 100, gCal.tiltMin, gCal.tiltMax));
}

void begin() {
  panServo.attach(PAN_PIN);
  tiltServo.attach(TILT_PIN);

  // The H-bridge enable is tied HIGH to 3.3V in hardware (always enabled), so
  // the firmware leaves it alone -- GPIO 1 (MOTOR_SPEED_PIN) is free. Speed
  // comes from PWM on the direction inputs (sign-magnitude).

  // PWM the four direction inputs on explicit LEDC channels 2-5 (avoiding the
  // camera's channel 0). Two channels per motor give independent proportional
  // speed without separate enable pins.
  ledcAttachChannel(RIGHT_MOTOR_IN1, PWMFreq, PWMResolution, 2);
  ledcAttachChannel(RIGHT_MOTOR_IN2, PWMFreq, PWMResolution, 3);
  ledcAttachChannel(LEFT_MOTOR_IN1,  PWMFreq, PWMResolution, 4);
  ledcAttachChannel(LEFT_MOTOR_IN2,  PWMFreq, PWMResolution, 5);
  tankDrive(0, 0);
}

void safeStop() {
  tankDrive(0, 0);
  panServo.write(90);
  tiltServo.write(90);
}

bool handleCommand(const std::string& msg) {
  std::istringstream ss(msg);
  std::string cmd;
  int x = 0, y = 0;
  ss >> cmd >> x >> y;
  if (cmd == "tank") tankDrive(x, y);
  else if (cmd == "camr") cameraControl(x, y);
  else return false;
  return true;
}

// From gCal, so values reflect the live, defaulted state.
String calibrationJson() {
  String json;
  json += "\"mot_swap\":"  + String(gCal.motSwap ? 1 : 0) + ",";
  json += "\"mot_inv_l\":" + String(gCal.motInvL ? 1 : 0) + ",";
  json += "\"mot_inv_r\":" + String(gCal.motInvR ? 1 : 0) + ",";
  json += "\"mot_l_min\":" + String(gCal.lMin) + ",";
  json += "\"mot_l_max\":" + String(gCal.lMax) + ",";
  json += "\"mot_r_min\":" + String(gCal.rMin) + ",";
  json += "\"mot_r_max\":" + String(gCal.rMax) + ",";
  json += "\"cam_swap\":"  + String(gCal.camSwap ? 1 : 0) + ",";
  json += "\"pan_inv\":"   + String(gCal.panInv ? 1 : 0) + ",";
  json += "\"tilt_inv\":"  + String(gCal.tiltInv ? 1 : 0) + ",";
  json += "\"pan_min\":"   + String(gCal.panMin) + ",";
  json += "\"pan_max\":"   + String(gCal.panMax) + ",";
  json += "\"tilt_min\":"  + String(gCal.tiltMin) + ",";
  json += "\"tilt_max\":"  + String(gCal.tiltMax);
  return json;
}

void batteryTick(AsyncWebSocket& ws) {
#if BATTERY_PIN >= 0
  static uint32_t lastBattery = 0;
  if (millis() - lastBattery > 2000) {
    lastBattery = millis();
    if (ws.count() > 0) {
      uint32_t mv = 0;
      for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(BATTERY_PIN);
      float vbat = (mv / 8.0f / 1000.0f) * BATTERY_DIVIDER;
      int pct = (int)((vbat - BATTERY_VMIN) / (BATTERY_VMAX - BATTERY_VMIN) * 100.0f);
      if (pct < 0) pct = 0;
      if (pct > 100) pct = 100;
      char buf[32];
      snprintf(buf, sizeof(buf), "bat %.2f %d", vbat, pct);
      ws.textAll(buf);
    }
  }
#endif
}

}  // namespace Car

#endif  // HAS_CAR
