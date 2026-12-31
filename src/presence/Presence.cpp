#include "../gen/profile.h"
#if HAS_PRESENCE

#include "Presence.h"

#include <atomic>

#include <jpeg_decoder.h>

#include "../PrefEdit.h"
#include "Motion.h"
#include "Occupancy.h"
#include "PersonModel.h"
#include "PersonVote.h"
#include "RadioLevel.h"
#include "RadioMotion.h"

namespace Presence {

static constexpr uint8_t WATCH_FPS = 3;
static constexpr uint32_t LOOK_MS = 400;           // time between two looks
static constexpr uint32_t CAMERA_LOST_MS = 5000;
static constexpr size_t JPEG_CAP = 180 * 1024;
static constexpr size_t RGB_CAP = 200 * 150 * 3;   // largest picture decode() makes
static constexpr int W = MotionDetector::WIDTH, H = MotionDetector::HEIGHT;

// The model wants a square, so it looks at the left and the right in turn.
static constexpr int WINDOWS = PersonVote::SIDES;
static constexpr int WINDOW_LEFT[WINDOWS] = {0, W - H};

struct Status {
  bool occupied = false, motion = false, person = false, radio = false, camera = false;
  float x = 0, y = 0;
  float score[WINDOWS] = {};
  float radioRatio = 0, noise = 0;
  uint8_t light = 0;
  uint32_t changedAt = 0, lastSeen = 0, lookMs = 0;
};

static CameraHandler* cam = nullptr;
static Status shared;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint32_t holdMs = 300000;
static volatile float personMin = 0.7f;
static volatile bool useRadio = false;

static uint8_t *jpeg, *rgb, *gray;

// `watch` owns modelPicture, modelWindow and modelScore, except while Running.
enum class Model { Off, Idle, Running, Done };
static std::atomic<Model> modelState{Model::Off};
static TaskHandle_t modelTask = nullptr;
static uint8_t* modelPicture;
static int modelWindow = 0;
static float modelScore = 0;

// Decodes at the scale that gives at least the needed detail, then resamples.
static bool decode(size_t len) {
  esp_jpeg_image_cfg_t cfg = {};
  cfg.indata = jpeg;
  cfg.indata_size = len;
  cfg.outbuf = rgb;
  cfg.outbuf_size = RGB_CAP;
  cfg.out_format = JPEG_IMAGE_FORMAT_RGB888;
  esp_jpeg_image_output_t out;
  if (esp_jpeg_get_image_info(&cfg, &out) != ESP_OK) return false;
  cfg.out_scale = out.width <= 400 ? JPEG_IMAGE_SCALE_1_2
                : out.width <= 800 ? JPEG_IMAGE_SCALE_1_4 : JPEG_IMAGE_SCALE_1_8;
  if (esp_jpeg_decode(&cfg, &out) != ESP_OK) return false;

  for (int y = 0; y < H; y++) {
    const uint8_t* row = rgb + (y * out.height / H) * out.width * 3;
    for (int x = 0; x < W; x++) {
      const uint8_t* p = row + (x * out.width / W) * 3;
      gray[y * W + x] = (p[0] + 2 * p[1] + p[2]) / 4;
    }
  }
  return true;
}

static float personScore(int window) {
  int8_t* in = PersonModel::input();
  constexpr int N = PersonModel::SIZE;
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++)
      in[y * N + x] = (int)modelPicture[(y * H / N) * W + WINDOW_LEFT[window] + x * H / N] - 128;
  return PersonModel::score();
}

static void recognize(void*) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    modelScore = personScore(modelWindow);
    modelState = Model::Done;
  }
}

static uint8_t averageLight() {
  uint32_t sum = 0;
  for (int i = 0; i < W * H; i++) sum += gray[i];
  return sum / (W * H);
}

static void watch(void*) {
  MotionDetector motion;
  Occupancy occupancy;
  RadioLevel radioLevel;
  Status s;
  uint32_t seq = 0, lastLook = 0;
  PersonVote vote;

  for (;;) {
    delay(20);
    uint32_t now = millis();
    if (now - lastLook < LOOK_MS) continue;

    size_t len = 0;
    uint32_t newSeq = cam->copyLatestFrame(jpeg, JPEG_CAP, len, seq);
    bool looked = newSeq != seq && decode(len);
    seq = newSeq;
    if (looked) {
      MotionDetector::Result r = motion.update(gray);
      s.motion = r.motion;
      if (r.motion) { s.x = r.x; s.y = r.y; }
      s.light = averageLight();
      s.noise = motion.noise();
      s.camera = true;
      s.lookMs = millis() - now;
      lastLook = now;
    } else if (now - lastLook > CAMERA_LOST_MS) {
      s.camera = s.motion = s.person = false;
      vote = {};
      for (float& score : s.score) score = 0;
    }

    if (modelState == Model::Done) {
      if (s.camera) {
        s.score[modelWindow] = modelScore;
        s.person = vote.update(modelWindow, modelScore, personMin);
      }
      modelWindow = (modelWindow + 1) % WINDOWS;
      modelState = Model::Idle;
    }
    if (looked && modelState == Model::Idle) {
      memcpy(modelPicture, gray, W * H);
      modelState = Model::Running;
      xTaskNotifyGive(modelTask);
    }

    static uint32_t lastRadio = 0;
    float variation;
    if (now - lastRadio >= 500 && RadioMotion::sample(variation)) {
      lastRadio = now;
      s.radio = radioLevel.update(variation);
      s.radioRatio = radioLevel.ratio();
    }

    occupancy.setHold(holdMs);
    bool was = s.occupied;
    // Each picture may count once, or a single noisy one would confirm itself.
    bool moved = (looked && s.motion) || (useRadio && s.radio);
    s.occupied = occupancy.update(now, moved, s.person);
    s.changedAt = occupancy.changedAt();
    s.lastSeen = occupancy.lastSeen();
    if (s.occupied != was) Serial.printf("[presence] %s\n", s.occupied ? "occupied" : "empty");

    portENTER_CRITICAL(&mux);
    shared = s;
    portEXIT_CRITICAL(&mux);
  }
}

static String statusJson() {
  portENTER_CRITICAL(&mux);
  Status s = shared;
  portEXIT_CRITICAL(&mux);
  uint32_t now = millis();
  char buf[360];
  snprintf(buf, sizeof(buf),
           "{\"occupied\":%s,\"for_s\":%lu,\"last_seen_s\":%ld,\"motion\":%s,\"person\":%s,"
           "\"radio\":%s,\"x\":%.2f,\"y\":%.2f,\"score_left\":%.2f,\"score_right\":%.2f,"
           "\"radio_ratio\":%.1f,\"light\":%u,\"noise\":%.1f,\"camera\":%s,\"look_ms\":%lu}",
           s.occupied ? "true" : "false", (unsigned long)((now - s.changedAt) / 1000),
           s.lastSeen ? (long)((now - s.lastSeen) / 1000) : -1L,
           s.motion ? "true" : "false", s.person ? "true" : "false", s.radio ? "true" : "false",
           s.x, s.y, s.score[0], s.score[1], s.radioRatio, s.light, s.noise,
           s.camera ? "true" : "false", (unsigned long)s.lookMs);
  return buf;
}

void route(AsyncWebServer& server) {
  server.on("/presence", HTTP_GET, [](AsyncWebServerRequest* request) {
    if (!PrefEdit::checkAuth(request)) { request->send(401); return; }
    AsyncWebServerResponse* resp = request->beginResponse(200, "application/json", statusJson());
    resp->addHeader("Cache-Control", "no-store");
    request->send(resp);
  });
}

static long setting(const char* key, long fallback, long low, long high) {
  String v = PrefEdit::get(key);
  return v.length() ? constrain(v.toInt(), low, high) : fallback;
}

void loadSettings() {
  holdMs = setting("hold_s", 300, 5, 7200) * 1000;
  personMin = setting("person_min", 70, 1, 100) / 100.0f;
  useRadio = setting("use_radio", 0, 0, 1);
}

String settingsJson() {
  char buf[80];
  snprintf(buf, sizeof(buf), "\"hold_s\":%lu,\"person_min\":%d,\"use_radio\":%d",
           (unsigned long)(holdMs / 1000), (int)lroundf(personMin * 100), useRadio ? 1 : 0);
  return buf;
}

void begin(CameraHandler& camera) {
  cam = &camera;
  jpeg = (uint8_t*)ps_malloc(JPEG_CAP);
  rgb = (uint8_t*)ps_malloc(RGB_CAP);
  gray = (uint8_t*)ps_malloc(W * H);
  modelPicture = (uint8_t*)ps_malloc(W * H);
  if (!jpeg || !rgb || !gray || !modelPicture) {
    Serial.println("[presence] not enough memory");
    return;
  }
  // Below the priority of loop() and the stream servers, which share core 1.
  if (PersonModel::begin() &&
      xTaskCreatePinnedToCore(recognize, "person", 8192, nullptr, 0, &modelTask, 1) == pdPASS)
    modelState = Model::Idle;
  else
    Serial.println("[presence] person model failed to start");
  RadioMotion::begin();
  camera.setBackgroundFPS(WATCH_FPS);
  xTaskCreatePinnedToCore(watch, "presence", 12288, nullptr, 1, nullptr, 0);
}

void tick(AsyncWebSocket& ws) {
  static uint32_t last = 0;
  if (ws.count() == 0 || millis() - last < 500) return;
  last = millis();
  ws.textAll("presence " + statusJson());
}

}  // namespace Presence

#endif
