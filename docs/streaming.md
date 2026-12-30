# Video streaming

All video is JPEG. The OV2640 sensor compresses each frame itself and has no
H.264 encoder. Frames go out three ways at once:

| Viewer | Address | Server |
|---|---|---|
| web page | `/Camera` WebSocket on port 80 | AsyncWebServer |
| browsers, VLC, ffmpeg, NVRs | `http://<host>:81/stream` | `MjpegStreamServer` |
| RTSP clients | `rtsp://<host>:554/mjpeg/1` | `RtspStreamServer` |

## Capture

`CameraHandler::sendFrame()`, called from `loop()`, is the only code that takes
frames for streaming. It is paced by one frame-rate cap, which limits the load
from all viewers together, and it takes no frames when nobody is watching.

Each frame is copied to a shared double buffer for the stream servers and sent to
every `/Camera` client. A client that still has a frame waiting is skipped.
The camera's own buffer is returned at once.

The stream servers read frames with `copyLatestFrame()`. They call
`addStreamClient()` and `removeStreamClient()` so that capture runs while they
have viewers.

The camera is initialized at UXGA, so that its buffers fit any size, and then
runs at the streaming size. It uses two buffers in PSRAM and always gives the
newest frame.

## Resolution

Streaming sizes are QVGA, CIF, VGA, SVGA and XGA, addressed by position (0 to 4).
Never pass `framesize_t` numbers between the page and the firmware: their values
differ between esp32-camera versions.

Every 2 seconds the firmware checks how many frames it had to skip. Above 25 % it
drops one size. After two clean checks it goes back up one, as far as the size the
user chose. The lock button turns this off.

It also prints a line to the serial port: frame rate, size, dropped frames, queue
length and WiFi signal strength.

## Snapshots

`GET /snapshot?res=<0-4>` pauses the stream, switches the sensor to VGA, SVGA,
XGA, SXGA or UXGA at higher quality, takes one frame, and resumes.

## Why the stream servers have their own tasks

All AsyncWebServer handlers and sockets share one task. A handler that waits
there also holds up the control socket. The stream servers do need to wait, for
the next frame and for slow clients, so each has its own port and its own
FreeRTOS task, based on `StreamServer`.

With both stream servers and the web page running, the control socket's round
trip stayed at about 5 ms.

### MJPEG

Up to four clients. Each has its own copy of the frame being sent and its own
position in it, written with `send(..., MSG_DONTWAIT)`. A slow client skips
frames without slowing the others.

Do not test `availableForWrite()` before writing. It always returns 0 on this
network client.

### RTSP

RTP/JPEG (RFC 2435), over TCP or UDP, with several clients at a time. It uses the
copy of Micro-RTSP in `libraries/Micro-RTSP`, changed as follows:

- The RTP frame size follows the current resolution.
- `DESCRIBE`, `SETUP` and `PLAY` require the password.
- Only the loop in `RtspStreamServer::run()` deletes sessions. The original also
  deleted them in `CStreamer`, which crashed the board on disconnect.
- The request buffer and parser state belong to each session. They were shared by
  all sessions.
- A session releases the shared UDP sockets only if it opened them. The original
  released them after TCP sessions too, and UDP then stopped working.
- The `SETUP` reply does not name a source address. The original sent 127.0.0.1,
  so a client behind a firewall never opened the path from the camera.

The RTP packet buffer in `CStreamer::SendRtpPacket` is still shared. That is safe
because one task serves all sessions in turn.

## Password

Every port uses the device password (default `camcar`), which can be changed at
`/config`.

- The web page asks for it and keeps it in a cookie.
- Ports 81 and 554 use Basic auth, with the user name `camcar` or none:
  `http://camcar:<password>@<host>:81/stream`.
- Command-line requests to port 80 must leave the user name empty:
  `curl -u :<password>`.

Nothing is encrypted, so use the board on a trusted network only. A changed
password applies to new connections.
