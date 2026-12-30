# Camera clock (XCLK) and WiFi interference

The ESP32 generates the clock that drives the camera sensor. A faster clock gives
more frames per second, but at many frequencies it radiates into the 2.4 GHz band
and ruins the board's own WiFi: 0 to 2 fps, stalls of several hundred
milliseconds, and TCP retransmits. See espressif/arduino-esp32 #5834.

The camera therefore starts at 8 MHz, which has been safe on every board tried.
At 8 MHz the sensor gives about 10 fps, at almost any resolution up to XGA.

## Which frequencies are clean

The interference does not rise steadily with frequency. A bad spot is where a
harmonic of the clock lands in the WiFi channel, so there are narrow clean bands
between bad ones. They depend on the board and on the access point's channel, and
they move when the channel changes.

Measured on one network, streaming SVGA:

| Board | Clean at | Frame rate |
|---|---|---|
| Freenove S3 | 13.5 to 14.5 MHz | about 18 fps |
| AI-Thinker | about 17 MHz | about 11 fps |

## Changing it

- The clock menu in the web page, or the `Xclk,<MHz>` command, sets any value
  from 2 to 20 MHz.
- **Auto-tune** tries 8 to 20 MHz in 0.5 MHz steps, measures the delivered frame
  rate at each, and keeps the fastest. It needs one page open and no viewer on
  port 81 or 554.

Both are saved. After a reboot the camera still starts at 8 MHz and changes to
the saved clock once WiFi has joined, so a bad value cannot stop the board from
joining.

If a saved clock disturbs WiFi, press the camera-stop button. That turns the
clock off. Then choose a lower one.

## Telling interference from other faults

`ping` the board and the access point. The ESP32 only uses 2.4 GHz, while a
laptop is often on 5 GHz, so a slow board next to a fast access point does not by
itself prove a firmware fault. Then stop the camera and ping the board again. If
the pings improve, the clock is the cause.
