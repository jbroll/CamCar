# Presence detection

`PROFILE=presence` turns a camera board into a sensor that reports whether anyone
is in the room and where they last moved. It uses only the camera and the WiFi
radio. The live view, snapshots and streams work as in the `camera` profile.

```bash
make upload TARGET=cam PROFILE=presence
```

The board is then at `http://presence-<id>.local/`.

## Reading it

`GET /presence` returns JSON. It takes the device password or the login cookie.

```bash
curl -u :camcar http://presence-f0f884.local/presence
```

| Field | Meaning |
|---|---|
| `occupied` | someone is in the room |
| `for_s` | seconds since `occupied` last changed |
| `last_seen_s` | seconds since the last movement or person, -1 for never |
| `motion` | movement in the latest picture |
| `person` | a person was recognized, whether or not `occupied` is true |
| `radio` | the WiFi signal is varying as it does when something moves |
| `x`, `y` | middle of the last movement, 0 to 1 from the top left of the picture |
| `score_left`, `score_right` | person score of each side of the picture, 0 to 1 |
| `radio_ratio` | variation of the WiFi signal, 1 is its usual quiet level |
| `light` | average brightness, 0 to 255, after the camera's own exposure control |
| `noise` | average picture noise, in the same units as `light` |
| `camera` | false when no picture has come for 5 seconds |
| `look_ms` | time spent looking for motion in the latest picture, without the person model |

The web page shows the same values. It gets them as a text message on the
`/Camera` socket, see [control-protocol.md](control-protocol.md).

## Settings

Set these in the web page or at `/config`.

| Key | Default | Meaning |
|---|---|---|
| `hold_s` | 300 | seconds without movement or a person before the room is empty, 5 to 7200 |
| `person_min` | 70 | person score needed, 1 to 100 |
| `use_radio` | 0 | 1 makes WiFi signal movement count as motion |

## Method

The board looks at a picture every 400 ms, or as often as it can.

**Motion** (`Motion.h`). The picture is reduced to 160x120 grey and split into
16x12 cells. Each cell is compared with a reference that follows the picture
slowly. The change common to the whole picture is taken off, and the noise of
each cell is learned. Three changed cells that touch are motion.

A change of brightness across the whole picture is a lamp, a cloud or the
camera's exposure control. The detector then waits until the brightness has been
steady for four pictures.

**Person** (`PersonModel.cpp`, `PersonVote.h`). TensorFlow's `person_detect` model sees a 96x96
square, so it looks at the left and the right of the picture in turn. A person
counts after two high scores in a row on one side. The model runs all the time.
One run needs about 0.7 seconds of processor time on the AI-Thinker, so it has
its own task on core 1. Frame capture and the stream servers use that core first,
so the model gets slower while someone is watching. Motion is checked on core 0
and does not wait for the model.

**WiFi signal** (`RadioMotion.cpp`). The board pings the router every 50 ms and
measures how much the strength of the received subcarriers varies. More than
three times the quiet level, twice in a row, is movement. It works in the dark
but also reacts to movement in the next room, so it is off by default.

**Occupancy** (`Occupancy.h`). Two pictures with motion within 2 seconds make the
room occupied. Motion or a recognized person keeps it occupied. A person score
alone does not start it, since the model can take furniture for a person.

`Motion.h`, `Occupancy.h`, `PersonVote.h` and `RadioLevel.h` do not use Arduino code.
`make test-unit` tests them on a computer.

## Limits

- In full darkness the camera sees nothing. Only the WiFi signal is left.
- In low light the picture is noisy. The learned noise level rises, and only
  larger or higher-contrast movement is seen.
- Someone who enters while the light is changing is seen once it is steady. A
  television that lights an otherwise dark room can delay this.
- Someone who sits still and is not recognized is reported gone after `hold_s`.
- `x` is a position in the picture. It is not a distance.
- Pets are motion.
