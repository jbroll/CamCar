#ifndef RADIO_MOTION_H
#define RADIO_MOTION_H

// Measures how people moving disturb the WiFi signal from the router. Works in
// the dark. Needs the board to be joined to a network.
namespace RadioMotion {
void begin();
bool sample(float& variation);   // false until enough packets have arrived
}

#endif
