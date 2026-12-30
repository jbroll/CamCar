# Development

## Layout

| Path | Holds |
|---|---|
| `CamCar.ino`, `src/` | firmware |
| `webroot/` | web page |
| `src/gen/` | generated from `webroot/`, `.env` and the profile; not in git |
| `libraries/Micro-RTSP` | changed copy of the RTSP library |
| `partitions/` | S3 flash layout |
| `scripts/` | build scripts |
| `tests/unit/` | presence detector tests that run on a computer |
| `tests/functional.py` | tests that run against a live board |

[architecture.md](architecture.md) describes the modules.

## Build

| Command | Does |
|---|---|
| `make install` | installs the esp32 core and libraries |
| `make build` | compiles |
| `make build-all` | compiles all six board and profile combinations |
| `make upload` | builds and flashes over USB |
| `make upload-ota HOST=<board>` | builds and flashes over WiFi |
| `make monitor` | serial monitor at 115200 |
| `make test-unit` | runs the presence detector tests, without a board |
| `make test HOST=<board>` | runs the tests |

| Variable | Values |
|---|---|
| `TARGET` | `s3` (default) or `cam` |
| `PROFILE` | `car` (default), `camera` or `presence` |
| `PORT` | default `/dev/ttyACM0` for `s3`, `/dev/ttyUSB0` for `cam` |
| `DEVICE_PASS` | device password, default `camcar` |

Output goes to `build/<target>-<profile>/`. Run one build at a time, because all
builds share `src/gen/`.

After changing shared code, run `make build-all`.

The build needs esp32 core 3.x (3.3.5 to 3.3.8 have been used). Core 3 replaced
`ledcSetup` and `ledcAttachPin` with `ledcAttach` and `ledcAttachChannel`.

### Board options

- **S3**: OPI PSRAM, 16 MB flash, and the layout in
  `partitions/camcar_ota_16MB.csv`, which has two app slots for updates over WiFi.
- **AI-Thinker**: the core's `min_spiffs` layout, with two 1.9 MB app slots. The
  flash runs in DIO mode because some modules restart endlessly in QIO.

The Makefile copies the S3 layout to `partitions.csv` and removes it for the
AI-Thinker, since a file with that name overrides the board option.

A board that has never had one of these layouts needs one flash over USB before
updates over WiFi work.

## Tests

`make test` needs a board on the network, and `ffmpeg` for the RTSP tests. It
needs no Python packages. Tests for another profile are skipped.

Pass options with `TESTFLAGS`:

| Option | Does |
|---|---|
| `--only <names>` | runs the named tests, separated by commas |
| `--dur <seconds>` | sample time per stream, default 4 |
| `--clients <n>` | clients in the multi-client test, default 4 |
| `--with-xclk` | also changes the camera clock, which can disturb WiFi |
| `--xclk-restore <MHz>` | clock to set afterwards, default 14 |

## Serial port

Opening the serial port restarts the board, so the video stops. Use the frame
rate and size shown in the web page to watch a running board.
