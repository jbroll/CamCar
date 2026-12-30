# Architecture

CamCar is one Arduino sketch that builds as different firmware depending on
`PROFILE`, for either board (`TARGET`). See [streaming.md](streaming.md) for the
video path and [camera-clock.md](camera-clock.md) for the camera clock.

## Modules

| File | Holds | Profiles |
|---|---|---|
| `CamCar.ino` | `setup()` and `loop()` | all |
| `src/WifiLink.*` | station join, reconnect, setup access point, hostname | all |
| `src/WebRoutes.*` | port-80 routes, `/Camera` and `/Control` sockets | all |
| `src/CameraSettings.*` | camera commands, saved clock and frame rate, light | all |
| `src/Camera.*` | capture, resolution, snapshots, clock auto-tune | all |
| `src/StreamServer.h`, `MjpegStreamServer.h`, `RtspStreamServer.h` | video on ports 81 and 554 | all |
| `src/PrefEdit.h`, `src/Prefs.h` | stored settings and password checks | all |
| `src/OtaWeb.h` | firmware update at `/update` | all |
| `src/Car.*` | motors, servos, calibration, battery | `car` |
| `src/presence/*` | [presence detection](presence.md) and `/presence` | `presence` |
| `webroot/app.js`, `style.css` | camera page | all |
| `webroot/drive.js`, `drive.css`, `joystick.js` | joysticks, battery, calibration page | `car` |
| `webroot/presence.js`, `presence.css` | occupancy display and settings | `presence` |

Every GPIO is defined in `src/board_config_esp32s3.h` or
`src/board_config_esp32cam.h`. `src/board_config.h` includes the right one.

`Prefs.h` and `OtaWeb.h` define globals, so each may be included in only one
source file. `PrefEdit.h` can be included anywhere.

## Profiles

`scripts/gen-profile.sh` writes `src/gen/profile.h` with `PROFILE_NAME`,
`PROFILE_TITLE`, `HOSTNAME_PREFIX`, `HAS_CAR` and `HAS_PRESENCE`. It empties
`src/gen/` when the profile changes, because Arduino compiles everything in that
folder.

- In `index.html`, lines between `<!-- car -->` and `<!-- /car -->` are left out
  of other profiles. `<!-- presence -->` works the same way. `@TITLE@` becomes
  the profile's title.
- `drive.js` and `presence.js` listen for the `device-status`, `settings-open` and
  `settings-loaded` document events that `app.js` sends, so `app.js` has no code
  for one profile.
- With `HAS_PRESENCE`, the camera takes 3 frames a second when nobody is
  watching. Otherwise it takes none.
- `/config.json` reports the running profile as `profile`.
- Drive calibration stays stored on camera firmware, so a board can go back to
  `car` without recalibrating.

## Web page files

There is no filesystem on the board. `make` turns `webroot/` into C++ under
`src/gen/`, and `WebHandler` serves it from flash, already gzipped.

| Script | Writes |
|---|---|
| `scripts/file-entry.sh` | one gzipped byte array per web file |
| `scripts/file-system.sh` | `file-entries.cpp`, the table of files |
| `scripts/gen-secrets.sh` | `secrets.h`, from `.env` |
| `scripts/gen-profile.sh` | `profile.h`, from `PROFILE` |

The Arduino IDE does not run these scripts.

## WiFi and stored settings

Settings live in the board's NVS, in the `config` namespace, with the keys listed
in `src/Prefs.h`. They can be edited at `/config`.

`.env` only supplies the first values. The build puts them in `secrets.h`, and
the board copies them to NVS on its first boot. After that NVS is used, so
reflashing with a different `.env` does not change a board's network.

The board tries to join WiFi for 45 seconds. With no credentials, or on a
timeout, it starts the setup access point. Changing the network at `/config`
reboots the board, after the reply has been sent.

`WiFi.setSleep(false)` is called after the board has joined. It has no effect
before.

The build-time WiFi credentials can be read out of the flash by anyone holding
the board.

## Motor and servo output

The motor driver's enable pins are tied high. Each motor has two inputs. The
firmware puts PWM on the input for the wanted direction and holds the other low.
`tankDrive(x, y)` mixes throttle and turn into left and right speeds, and
`cameraControl(x, y)` sets the pan and tilt angles.

The S3 has 8 LEDC channels. The camera clock uses channel 0 and the motors use
channels 2 to 5, set explicitly because automatic assignment can take the
camera's channel. ESP32Servo takes what is left.
