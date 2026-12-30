# Control protocol

The web page and the board exchange text messages over two WebSockets on port 80.
Both need the login cookie or the device password.

## Page to board: `/Control`

| Message | Effect |
|---|---|
| `Resolution,<0-4>` | streaming size: QVGA, CIF, VGA, SVGA, XGA |
| `Quality,<4-63>` | JPEG quality, lower is sharper and larger |
| `Fps,<n>` | frame-rate cap, saved |
| `Xclk,<MHz>` | [camera clock](camera-clock.md), 2 to 20, fractions allowed, saved |
| `XclkScan` | start auto-tune |
| `Camera,<0\|1>` | stop or start the camera |
| `Lock,<0\|1>` | 1 keeps the resolution fixed |
| `Light,<0\|1>` | headlight |
| `tank <x> <y>` | drive, each -100 to 100 (`car` only) |
| `camr <x> <y>` | pan and tilt, each -100 to 100 (`car` only) |

On the car, the motors stop and the servos center when a `/Control` client
disconnects.

## Board to page: `/Camera`

Binary messages are JPEG frames. Text messages are:

| Message | Meaning |
|---|---|
| `up <seconds>` | time since boot |
| `fps <n>` | current frame-rate cap |
| `bat <volts> <percent>` | battery, every 2 seconds (`car` on the S3) |
| `presence <json>` | [presence readings](presence.md), every 500 ms (`presence` only) |
| `scanstart` | auto-tune has started |
| `scan <MHz> <fps>` | one auto-tune result |
| `scanbest <MHz>` | auto-tune has finished |

Several pages can watch at once. Auto-tune messages go only to the page that
connected last.
