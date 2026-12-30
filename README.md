# CamCar — ESP32 camera and camera-car firmware

Firmware for the **Freenove ESP32-S3-WROOM CAM** and the classic **AI-Thinker
ESP32-CAM**. It streams live JPEG video and serves a self-contained web UI from
flash. It builds in two profiles, each for either board:

- **`car`** (default): camera, tank motors, pan/tilt servos and the joystick UI
- **`camera`**: live view, snapshots and camera settings only. The motor and
  servo pins are left alone.

Built as an Arduino sketch compiled with `arduino-cli` via the `Makefile`.
For the authoritative, in-depth notes (architecture, gotchas, the hard-won
lessons), see [`CLAUDE.md`](CLAUDE.md) — it is kept current; this README is the
overview.

## Features

- **Live video** three ways, all fed concurrently from one paced capture
  (a single producer fans each frame out to every viewer):
  - in-page WebSocket JPEG stream (the web UI; one viewer at a time)
  - **HTTP-MJPEG**, **multi-client**, at `:81/stream`
    (`multipart/x-mixed-replace`) for VLC, ffmpeg, Home Assistant, NVRs, Motion
  - **RTSP / RTP-JPEG**, **multi-client**, at `rtsp://<host>:554/mjpeg/1`
    (TCP-interleaved or UDP) for NVR-native clients
- **Tank drive** (`car`) — proportional differential drive on both tracks (sign-magnitude
  PWM), plus **pan/tilt** camera gimbal, both via on-screen multi-touch joysticks
- **High-res snapshot** — `GET /snapshot?res=<0–4>[&download=1]`, up to UXGA
  (1600×1200); view or download
- **Camera controls** in the UI — resolution and JPEG-quality menus, a
  resolution **lock**, a **headlight** toggle, and a **camera stop** button
- **Adaptive resolution** — backs off under WiFi congestion, recovers when clear
- **XCLK tuning** — a camera-clock menu and one-click **auto-tune** that finds the
  fastest WiFi-clean clock for your network (see *The XCLK story* below)
- **Status readouts** — fps / resolution / KB-per-frame, device uptime, and
  battery voltage (`car` on the S3, with a divider on GPIO 1)
- **Network niceties** — `camcar-<id>.local` (`car`) or `cam-<id>.local`
  (`camera`) via mDNS, a DHCP hostname, and a
  `/config` page for WiFi + settings

## Hardware

The camera is onboard (no wiring). Drive hardware wires to the GPIOs defined in
[`src/board_config.h`](src/board_config.h) — that file (per board) is the single
source of truth for every pin. Summary for the **Freenove S3**:

| Signal | GPIO | Notes |
|---|---|---|
| Right motor IN1 / IN2 | 41 / 42 | PWM (sign-magnitude) |
| Left motor IN1 / IN2 | 40 / 39 | PWM |
| Motor driver **EN** | — | **tie HIGH to 3.3 V** (leave L298N ENA/ENB jumpers on) |
| Pan / Tilt servo | 47 / 21 | |
| Headlight LED | 14 | |
| Battery sense | 1 | ADC1_CH0, via a resistor divider (optional) |
| Status LED | 2 | onboard |

The AI-Thinker ESP32-CAM map (tighter — IO is mostly consumed by the camera) is
in [`src/board_config_esp32cam.h`](src/board_config_esp32cam.h).

## Build & flash

Everything goes through the `Makefile`. The board defaults to the S3; override
with `TARGET=cam` for the AI-Thinker. The profile defaults to `car`; override with
`PROFILE=camera`.

```bash
make install              # esp32 core 3.x + libs (ESP32Servo, Async TCP, ESP Async WebServer)
make build                # regenerate embedded web assets, then arduino-cli compile
make upload               # build + flash over PORT (S3: /dev/ttyACM0, CAM: /dev/ttyUSB0)
make monitor              # serial monitor @ 115200  (resets the board — see Gotchas)
make test                 # functional suite vs a live board (HOST=…); needs ffmpeg for RTSP

make upload TARGET=cam PROFILE=camera   # camera-only firmware on the AI-Thinker
make build-all                          # compile all four board/profile combinations
make upload-ota PROFILE=camera HOST=camcar-f0f5bd.local   # flash over WiFi
```

Binaries land in `build/<target>-<profile>/CamCar.ino.bin`. A board can switch
profile with `make upload-ota` or the Firmware Update box in the web UI. WiFi
settings, passwords and drive calibration stay on the board. A board without a
hostname of its own changes name, from `camcar-<id>` to `cam-<id>` or back.

`make build` (compile) is the primary way to verify **without a board**.
`make test` takes the device password as `DEVICE_PASS=` (default `camcar`).

**WiFi credentials** are not in source: copy `.env.example` → `.env` (gitignored),
set `WIFI_SSID` / `WIFI_PASSWORD`; the build bakes them into `src/gen/secrets.h`,
which is seeded into NVS on first boot. With no credentials the board starts a
setup access point (`CamCar-setup` / `camcarsetup`) serving
`http://192.168.4.1/config`.

## Using it

1. Flash, then find the board: `http://camcar-<id>.local/` or
   `http://cam-<id>.local/` (mDNS), or the IP from the serial log / your router.
2. On the car, drive with the left joystick, aim the camera with the right; the top-right
   menus set resolution / quality / camera clock; buttons handle lock, headlight,
   snapshot, and camera stop.
3. For an external viewer (VLC, ffmpeg, NVR, Motion) open the HTTP-MJPEG stream
   at `http://<host>:81/stream` or the RTSP stream at `rtsp://<host>:554/mjpeg/1`.
   Both accept several simultaneous clients.

### Endpoints

| Path | What |
|---|---|
| `/` | web UI |
| `/Camera` (WS) | live JPEG frames |
| `/Control` (WS) | camera and light commands, plus drive commands on the car |
| `:81/stream` | HTTP-MJPEG (`multipart/x-mixed-replace`), multi-client |
| `rtsp://<host>:554/mjpeg/1` | RTSP / RTP-JPEG, multi-client (TCP or UDP) |
| `/snapshot?res=<0–4>[&download=1]` | one high-res still (up to UXGA) |
| `/config` | WiFi + settings editor (NVS) |

## The XCLK story (the most important thing to know)

The camera's master clock (XCLK) **boots at 8 MHz** — the always-safe value.
Raising it increases the frame rate, but at many frequencies the LEDC-generated
clock radiates into the 2.4 GHz band and wrecks WiFi throughput. The clean
frequencies are a *comb of narrow bands* whose positions depend on your board
**and** your WiFi channel — so there's no universal "best" value.

The UI's **Auto-tune** button handles this: the firmware sweeps 8–20 MHz (0.5 MHz
steps), scores each by delivered fps, and adopts + persists the fastest clean one
(e.g. ~14.5 MHz / ~+80 % fps on a clean S3 link). It **boots safe at 8 MHz** and
applies the saved value only after WiFi associates; the **camera-stop** button is
the recovery if a saved clock ever disturbs WiFi (stopping it halts the XCLK and
clears the air). Full background is in `CLAUDE.md`.

## Gotchas

- **Opening a serial monitor resets the board** (the USB-serial chip toggles
  reset), so the video stream drops. Use the in-browser stats overlay for live
  monitoring, not `make monitor`.
- **Single WS viewer** — the in-page `/Camera` WebSocket streams to one client at
  a time; a second `/Camera` connection steals the stream. (The `:81` MJPEG and
  `:554` RTSP servers each serve several concurrent clients — only the WS path is
  single-viewer.)
- `src/gen/` is generated and gitignored — edit `webroot/` / `.env` and rebuild.

## License & credits

MIT — see [LICENSE](LICENSE).

- Original ESP32-CAM project by **Ujwal Nandanwar**
- Ported to the Freenove ESP32-S3 and extended by **John B. Roll Jr.**
- Joystick UI adapted from the MIT-licensed Bobboteck JoyStick project
  (© 2015 Roberto D'Amico)
