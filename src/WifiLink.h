#ifndef WIFI_LINK_H
#define WIFI_LINK_H

#include <Arduino.h>

// Station join with retries, setup-AP fallback, mDNS name, and reconnection.
namespace WifiLink {
String hostname();   // "hostname" pref, else HOSTNAME_PREFIX-<low 3 MAC bytes>
void begin();
void loop();
}

#endif
