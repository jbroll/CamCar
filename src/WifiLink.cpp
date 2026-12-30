#include "WifiLink.h"

#include <ESPmDNS.h>
#include <WiFi.h>

#include "PrefEdit.h"
#include "board_config.h"
#include "gen/profile.h"
#include "gen/secrets.h"

namespace WifiLink {

// WiFi connection behaviour. A marginal/detuned antenna (e.g. header pins near
// the module) often misses the *first* association but holds the link fine once
// up, so we re-issue WiFi.begin() in cycles instead of giving up after one
// window, and reconnect on drops rather than stranding the board offline.
#define WIFI_CONNECT_TIMEOUT_MS 45000  // total boot window before falling back to SoftAP
#define WIFI_RETRY_INTERVAL_MS  7000   // re-issue WiFi.begin() this often while connecting
#define WIFI_CONNECT_BLINK_MS   250    // status LED toggle / poll interval
#define WIFI_RECONNECT_CHECK_MS 5000   // loop() reconnect-watchdog cadence
// TX power: lowered from max (19.5dBm). High TX draws current spikes that brown
// out a marginal supply and can self-interfere during the 4-way handshake -- a
// documented "reason 2 / auth expired" fix is ~8.5dBm. Bump back up if range suffers.
#define WIFI_TX_POWER           WIFI_POWER_8_5dBm

static bool gWifiStaActive = false;    // true once associated as STA (not SoftAP fallback)
static const char* SETUP_AP_SSID = "CamCar-setup";
static const char* SETUP_AP_PASSWORD = "camcarsetup";  // must be >= 8 chars (WPA2)

// Bring up a SoftAP so credentials can be entered at
// http://192.168.4.1/config when there is no usable station network.
static void startSetupAP() {
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(SETUP_AP_SSID, SETUP_AP_PASSWORD)) {
    Serial.println("Failed to start setup access point!");
    return;
  }
  Serial.printf("Setup AP started. SSID: %s  Password: %s\n",
                SETUP_AP_SSID, SETUP_AP_PASSWORD);
  Serial.print("Open http://");
  Serial.print(WiFi.softAPIP());
  Serial.println("/config to set WiFi credentials.");
}

// The "hostname" pref if set, else HOSTNAME_PREFIX and three MAC bytes, so that
// multiple boards on one LAN don't collide (e.g. camcar-3c71bf).
String hostname() {
  String h = PrefEdit::get("hostname");
  if (h.length() > 0) return h;
  uint64_t mac = ESP.getEfuseMac();
  // NB: getEfuseMac() is little-endian -- the LOW 24 bits hold the first
  // three octets (the Espressif OUI, identical on every board), so the
  // device-unique NIC suffix lives at bits 24..47. Using the low end here
  // gives every board the same name (observed: two boards, one hostname).
  char buf[20];
  snprintf(buf, sizeof(buf), HOSTNAME_PREFIX "-%02x%02x%02x",
           (uint8_t)(mac >> 24), (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  return String(buf);
}

// Read WiFi credentials from NVS (seeded from build-time .env defaults on
// first boot) and join as a station. With no stored SSID, or if the join
// times out, fall back to the setup SoftAP instead of blocking forever.
void begin() {
  PrefEdit::initStorage();

  // First boot: seed NVS from compile-time defaults if .env provided any.
  if (PrefEdit::get("ssid").length() == 0 && strlen(WIFI_SSID_DEFAULT) > 0) {
    PrefEdit::set("ssid", WIFI_SSID_DEFAULT);
    PrefEdit::set("password", WIFI_PASSWORD_DEFAULT);
    Serial.println("Seeded WiFi credentials from build-time defaults.");
  }

  String ssid = PrefEdit::get("ssid");
  String password = PrefEdit::get("password");

  if (ssid.length() == 0) {
    Serial.println("No WiFi credentials stored; starting setup AP.");
    startSetupAP();
    return;
  }

  String host = hostname();
  WiFi.persistent(false);           // creds live in NVS via PrefEdit; don't thrash WiFi flash
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(host.c_str());   // DHCP option 12 -> router shows the name
  WiFi.setAutoReconnect(true);      // IDF re-associates on drop (loop() backstops it)
  WiFi.setSleep(false);             // no modem-sleep: low, stable latency
  WiFi.setTxPower(WIFI_TX_POWER);   // max TX to push a marginal/detuned antenna over the line

  WiFi.begin(ssid.c_str(), password.c_str());
  Serial.printf("Connecting to WiFi network '%s' as '%s' ", ssid.c_str(), host.c_str());

  // Re-issue begin() in cycles: a marginal antenna can miss several attempts
  // before catching, so retry instead of dropping to SoftAP after one window.
  unsigned long start = millis();
  unsigned long lastBegin = start;
  while (WiFi.status() != WL_CONNECTED &&
         (millis() - start) < WIFI_CONNECT_TIMEOUT_MS) {
    if (millis() - lastBegin >= WIFI_RETRY_INTERVAL_MS) {
      Serial.print("[retry]");
      WiFi.disconnect();
      WiFi.begin(ssid.c_str(), password.c_str());
      lastBegin = millis();
    }
    digitalWrite(STATUS_LED, !digitalRead(STATUS_LED));  // Toggle LED
    Serial.print(".");
    delay(WIFI_CONNECT_BLINK_MS);
  }

  if (WiFi.status() == WL_CONNECTED) {
    // Re-assert after association so they reliably stick (power-save causes
    // ~400ms RTT spikes; TX power can reset on (re)assoc on some cores).
    WiFi.setSleep(false);
    WiFi.setTxPower(WIFI_TX_POWER);
    gWifiStaActive = true;           // arm the loop() reconnect watchdog
    Serial.print("\nConnected to the WiFi network at ");
    Serial.println(WiFi.localIP());
    Serial.printf("RSSI: %ld dBm  TX: %d (0.25dBm units)\n",
                  (long)WiFi.RSSI(), (int)WiFi.getTxPower());
    if (MDNS.begin(host.c_str())) {                 // -> http://<host>.local/
      MDNS.addService("http", "tcp", 80);
      Serial.printf("mDNS: http://%s.local/\n", host.c_str());
    }
  } else {
    Serial.println("\nWiFi connection timed out; starting setup AP.");
    startSetupAP();
  }
}

// loop() backstop: if we associated as STA and the link later drops, re-issue
// begin() periodically (belt-and-suspenders alongside setAutoReconnect). Does
// nothing in SoftAP-fallback mode (gWifiStaActive stays false).
void loop() {
  if (!gWifiStaActive) return;
  static uint32_t lastCheck = 0;
  if (millis() - lastCheck < WIFI_RECONNECT_CHECK_MS) return;
  lastCheck = millis();
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.println("[wifi] link down -- reconnecting");
  WiFi.disconnect();
  WiFi.begin(PrefEdit::get("ssid").c_str(), PrefEdit::get("password").c_str());
}

}  // namespace WifiLink
