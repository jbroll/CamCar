#include "../gen/profile.h"
#if HAS_PRESENCE

#include "RadioMotion.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cmath>
#include <esp_wifi.h>
#include <ping/ping_sock.h>

namespace RadioMotion {

static constexpr int WINDOW = 40;            // packets, about 2 s at PING_MS
static constexpr uint32_t PING_MS = 50;      // each reply is one measurement
static constexpr int LEGACY_BYTES = 128;     // 64 subcarriers, two bytes each

static float ring[WINDOW];
static uint32_t received = 0, reported = 0;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// Runs in the WiFi task for each packet. The spread of the subcarrier strengths
// divided by their mean does not change when the router's power does.
static void onSignal(void*, wifi_csi_info_t* info) {
  uint8_t* router = WiFi.BSSID();
  if (!info->buf || !router || memcmp(info->mac, router, 6) != 0) return;
  int n = 0;
  float sum = 0, squares = 0;
  int bytes = min((int)info->len, LEGACY_BYTES);
  for (int i = info->first_word_invalid ? 4 : 0; i + 1 < bytes; i += 2) {
    float power = (float)info->buf[i] * info->buf[i] + (float)info->buf[i + 1] * info->buf[i + 1];
    if (power == 0) continue;                // unused subcarrier
    n++;
    sum += sqrtf(power);
    squares += power;
  }
  if (n < 16) return;
  float mean = sum / n;
  float spread = sqrtf(fmaxf(0, squares / n - mean * mean)) / mean;
  portENTER_CRITICAL(&mux);
  ring[received++ % WINDOW] = spread;
  portEXIT_CRITICAL(&mux);
}

static void startPing() {
  esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
  IPAddress router = WiFi.gatewayIP();
  config.target_addr.type = IPADDR_TYPE_V4;
  config.target_addr.u_addr.ip4.addr = (uint32_t)router;
  config.count = ESP_PING_COUNT_INFINITE;
  config.interval_ms = PING_MS;
  config.data_size = 1;
  esp_ping_callbacks_t callbacks = {};
  esp_ping_handle_t handle;
  if (esp_ping_new_session(&config, &callbacks, &handle) == ESP_OK) esp_ping_start(handle);
}

void begin() {
  if (WiFi.status() != WL_CONNECTED) return;
  wifi_csi_config_t config = {};
  config.lltf_en = true;
  config.ltf_merge_en = true;
  config.channel_filter_en = false;
  if (esp_wifi_set_csi_config(&config) != ESP_OK ||
      esp_wifi_set_csi_rx_cb(onSignal, nullptr) != ESP_OK ||
      esp_wifi_set_csi(true) != ESP_OK) {
    Serial.println("[presence] no WiFi signal readings");
    return;
  }
  startPing();
}

bool sample(float& variation) {
  float copy[WINDOW];
  portENTER_CRITICAL(&mux);
  uint32_t count = received;
  memcpy(copy, ring, sizeof(copy));
  portEXIT_CRITICAL(&mux);
  if (count < WINDOW || count - reported < 5) return false;
  reported = count;

  float mean = 0, var = 0;
  for (float v : copy) mean += v / WINDOW;
  for (float v : copy) var += (v - mean) * (v - mean) / WINDOW;
  variation = sqrtf(var);
  return true;
}

}  // namespace RadioMotion

#endif
