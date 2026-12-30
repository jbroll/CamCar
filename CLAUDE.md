# CLAUDE.md

Arduino firmware for the Freenove ESP32-S3-WROOM CAM (`TARGET=s3`) and the
AI-Thinker ESP32-CAM (`TARGET=cam`). It builds as a camera car (`PROFILE=car`),
a camera (`PROFILE=camera`), or a room presence sensor (`PROFILE=presence`).

Keep this file short. Project knowledge goes in `docs/`, by subject:

- [development.md](docs/development.md): layout, build, flash, test
- [architecture.md](docs/architecture.md): modules, profiles, web files, settings
- [streaming.md](docs/streaming.md): capture, MJPEG, RTSP, passwords
- [camera-clock.md](docs/camera-clock.md): XCLK and WiFi interference
- [presence.md](docs/presence.md): presence detection
- [control-protocol.md](docs/control-protocol.md): WebSocket messages
- [WIRING.md](docs/WIRING.md): pins, power, parts

## Rules

- `make build` checks a change without a board. After changing shared code, run
  `make build-all`.
- Never edit `src/gen/`. Edit `webroot/` or `.env` and rebuild.
- GPIOs are defined only in `src/board_config_esp32s3.h` and `src/board_config_esp32cam.h`.
- The camera boots at 8 MHz. Read `docs/camera-clock.md` before changing that.
- Only `CameraHandler` takes frames. Stream servers use `copyLatestFrame()`.
- Never block in an AsyncWebServer handler.
- Pass resolutions as list positions, never as `framesize_t` numbers.
- Opening the serial port restarts the board.
