# Firmware and host notes

A small animated face for Grok Bot on the Waveshare ESP32-S3-LCD-1.69 V2 (ST7789V2, 240x280 panel, run in landscape at 280x240).
The host sends status as JSON over USB serial and the face changes expression.

```
grokface/
  firmware/            PlatformIO project (Arduino, Adafruit GFX, ArduinoJson)
    include/face_style.h   palette and shapes (edit this to restyle)
    include/config.h       timeouts, blink timing, backlight
    include/board_pins.h   LCD pins (from an earlier working project)
    src/main.cpp
  host/grokface        Node CLI + optional localhost HTTP bridge
```

## Hardware

- Board: Waveshare ESP32-S3-LCD-1.69 V2 (ESP32-S3 QFN56 rev 0.2, 16 MB flash, 8 MB PSRAM)
- Port: `/dev/cu.usbmodem101` (USB 303A:1001, native USB serial/JTAG)
- LCD pins: DC=4, CS=5, SCLK=6, MOSI=7, RST=8, BL=15. GPIO41 is held high (power latch), GPIO42 low (buzzer off).
- The display is driven with a raw ST7789 init, same as the sidebar project. TFT_eSPI crashed on this board.

## Flash

```bash
cd firmware
pio run -t upload          # build + flash
pio device monitor         # optional: watch the JSON acks
```

If the upload can't connect, hold BOOT, tap RESET, release BOOT, then upload again.

## Host bridge

One-time setup (installs `serialport` into `host/node_modules` only):

```bash
cd host && npm install
```

Optionally put it on your PATH: `ln -s host/grokface ~/.local/bin/grokface`

### CLI

```bash
grokface idle
grokface thinking "Reading the brief"
grokface working "Drafting DDN brief" --progress 40
grokface waiting_on_you "Need your OK on the draft"
grokface done "Brief sent"
grokface error "Calendar sync failed"
grokface sleeping
grokface ping                 # current state, uptime, firmware version
grokface brightness 120       # 0..255
grokface demo --delay 3       # cycle through every state
grokface list                 # show serial ports
```

Options: `--progress 0..100`, `--ttl SECONDS` (how long before it falls back to idle),
`--port /dev/cu.xxx` (skip auto-detect), `--direct` (bypass a running server).
Each call prints the device's ack line and exits 0 on `"ok":true`.

### HTTP

```bash
grokface serve                # http://127.0.0.1:8787, keeps the serial port open
curl -s -X POST http://127.0.0.1:8787/status \
  -H 'content-type: application/json' \
  -d '{"state":"working","text":"Drafting DDN brief","progress":40}'
curl -s http://127.0.0.1:8787/health
```

While `serve` runs it owns the port, and CLI calls route through it automatically.
It only listens on 127.0.0.1.

## Protocol

Newline-delimited JSON at 115200 over USB CDC.

| Message | Meaning |
|---|---|
| `{"state":"working","text":"...","progress":40,"ttl":120}` | set state. `text`, `progress`, `ttl` optional |
| `{"cmd":"ping"}` | reply with state, uptime, version |
| `{"cmd":"brightness","value":180}` | backlight 0..255 |

States: `idle`, `thinking`, `working`, `waiting_on_you`, `done`, `error`, `sleeping`
(aliases `waiting`, `sleep`, `happy`). Leaving out `text` shows a default label.
Use `\n` in text to force a line break. Text is limited to 2 lines and cut with "..." past that.
Non-ASCII characters are mapped to ASCII where possible.

Replies: `{"ok":true,"ack":"working","progress":40}` or `{"ok":false,"err":"unknown_state"}`.
On boot the device prints `{"hello":"grokface","v":"0.1.0","w":240,"h":280}`.

Timeouts (in `config.h`): thinking, working and error drop to idle after 5 min with no new
message. waiting_on_you holds 30 min. done shows 20 s. Idle turns into sleeping after 20 min,
and the backlight dims.

## Changing the style

Everything visual is in `firmware/include/face_style.h`.

- Palette: `COL_BG`, `COL_PLATE`, `COL_FG`, `COL_DIM`, `COL_TEXT` and a single `COL_ACCENT`. Use `RGB565(r,g,b)` with normal hex values.
- Face plate: `PLATE_ENABLED`, position, size and corner radius `PLATE_R`.
- Eyes: `EYE_W`, `EYE_H`, `EYE_SPACING`, `EYE_CY`. `EYE_ROUNDNESS` 100 gives pills or circles, lower values give rounded squares, 0 gives sharp rectangles.
- Mouth, motion, text and progress bar positions are in the same file.

The current shapes are a placeholder set (rounded plate, pill eyes, thin arc mouth). They are not
yet matched to the Grok Bot shapes from the app. Once there is a reference, update the values
above, or replace the drawing in `render()` in `src/main.cpp` if the shapes need new primitives.
Rebuild with `pio run -t upload`.


## Orientation

The firmware runs landscape, 280 wide by 240 tall. The orientation is `LCD_ORIENTATION` in `firmware/include/board_pins.h`.

- `LCD_ORIENTATION_USB_BOTTOM_CASE` (0x68, default) puts the USB-C port at the bottom of the picture and the buttons at the top. This is how the board sits in the Mac case.
- `LCD_ORIENTATION_USB_TOP` (0xA8) turns the picture 180 degrees, so the USB-C port is at the top.

To flip, change the `#define LCD_ORIENTATION` line to the other value and run `pio run -t upload` in `firmware/`. The 20 px panel offset applies to the long axis (`LCD_X_OFFSET`) in both orientations. Layout constants are in `firmware/include/face_style.h`.

## Celebrate reaction ("nice")

A 2.4 second reaction for when something good happens. It runs on its own on entering `done`, then settles into the happy done face. It also runs on demand as the `celebrate` state.

The motion is based on a reference clip. It has three beats: a lopsided smirk with a slight head tilt, a quick pucker with the eyes narrowing, then a release into a slow, smug closed-mouth smile with the tilt settling back. The face does this with squinting pill eyes (one lower than the other for the tilt), a smirk, pucker and wide smile mouth, and a small lift of the plate. It works in both the full-screen and compact layouts.

Trigger it:

- `./grokface celebrate` (aliases `nice`, `react nice`)
- `./grokface celebrate "Shipped"` shows the compact layout with that text.
- JSON: `{"state":"celebrate"}` (also accepts `"nice"`).

The length is `CELEB_S` in `firmware/include/config.h`. After the reaction the state returns to idle after the usual done hold time.

## Interaction: BOOT button and motion

Built for the closed case, where printed plungers press BOOT and PWR. PWR is untouched and still handles power.

| Input | Result | Event line |
| --- | --- | --- |
| BOOT short press | Happy poke bounce | `{"event":"boot_short"}` |
| BOOT hold (0.8 s) | Cycles brightness 255, 170, 90, 35 | `{"event":"boot_long","brightness":N}` |
| One tap on the case | Wakes from sleeping or idle with a small wide-eyed pop | `{"event":"tap"}` |
| Two quick taps | Feed. Plays the celebrate motion | `{"event":"double_tap"}` |
| Shake | Dizzy. Eyes spin and wobble for 2.4 s, then recover | `{"event":"shake"}` |

Events are JSON lines on the same USB serial port, mixed with command replies. Taps resolve about 0.35 s after the hit, because the firmware waits to see whether a second tap follows.

IMU: QMI8658C on I2C, SDA GPIO11, SCL GPIO10, address 0x6B. Source: Waveshare docs for the 1.69 board family and the arduino-esp32 variant `pins_arduino.h`. The boot line and `ping` reply report `"imu":true,"imu_who":5` (WHO_AM_I 0x05) when it initialised.

Thresholds are in `firmware/include/config.h`. A "hit" is a change in acceleration between samples (500 Hz, in g).

- `IMU_JERK_SPIKE_G` 0.55 is the hit level. Raise it if desk bumps trigger taps. Lower it if taps are missed.
- `IMU_CLUSTER_QUIET_MS` 330 is the gap that ends a group. One hit is a tap, two is a double tap, three or four are ignored.
- `IMU_SHAKE_HITS` 6 within `IMU_SHAKE_WINDOW_MS` 1000, each above `IMU_SHAKE_JERK_G` 0.9, makes a shake.
- `IMU_BOOT_IGNORE_MS` and `IMU_COOLDOWN_MS` suppress the first 1.5 s after boot and 1.5 s after a shake.

To tune inside the case, print and mount it first, since the case changes how taps feel. To watch events live: `cat /dev/cu.usbmodem2101`.
