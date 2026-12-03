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
grokface working "Drafting the brief" --progress 40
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
  -d '{"state":"working","text":"Drafting the brief","progress":40}'
curl -s http://127.0.0.1:8787/health
```

While `serve` runs it owns the port, and CLI calls route through it automatically.
It only listens on 127.0.0.1.

## Protocol

Newline-delimited JSON at 115200 over USB CDC.

| Message | Meaning |
|---|---|
| `{"state":"working","text":"...","progress":40,"ttl":120}` | set state. `text`, `progress`, `ttl` optional |
| `{"state":"excited","motion":"whoosh","exit":"slideout"}` | set state with an entry motion and an exit motion |
| `{"motion":"shake"}` | play a motion on the face that is showing |
| `{"cmd":"ping"}` | reply with state, uptime, version |
| `{"cmd":"brightness","value":180}` | backlight 0..255 |

States: `idle`, `thinking`, `working`, `waiting_on_you`, `done`, `error`, `sleeping`, `celebrate`,
`confused`, `oooh`, `smug`, `stare`, `grin`, `nervous`, `blank`, `excited`, `smirk`. The README has the full
table with aliases and hold times. Motions: `whoosh`, `slide`, `shake`, `bounce`, `lean`, `nod`, `none`.
Exit: `slideout` or `none`. Unknown names reply `unknown_state`, `unknown_motion` or `unknown_exit`. Leaving out `text` shows a default label.
Use `\n` in text to force a line break. Text is limited to 2 lines and cut with "..." past that.
Non-ASCII characters are mapped to ASCII where possible.

Replies: `{"ok":true,"ack":"working","progress":40}` or `{"ok":false,"err":"unknown_state"}`.
On boot the device prints `{"hello":"grokface","v":"0.2.0","w":280,"h":240,...}`.

Timeouts are in `config.h`. thinking, working and error drop to idle after 5 min with no new
message. waiting_on_you holds 30 min. done, celebrate, oooh, excited and grin show for 20 s
(`DONE_HOLD_MS`, `REACT_HOLD_MS`). confused, smug, stare, nervous, blank and smirk hold 60 s
(`EXPR_HOLD_MS`). Any new message restarts the timer. Idle turns into sleeping after 20 min,
and the backlight dims.

## Changing the style

Everything visual is in `firmware/include/face_style.h`.

- Palette: `COL_BG`, `COL_PLATE`, `COL_FG`, `COL_DIM`, `COL_TEXT` and a single `COL_ACCENT`. Use `RGB565(r,g,b)` with normal hex values.
- Face plate: `PLATE_ENABLED`, position, size and corner radius `PLATE_R`.
- Eyes: `EYE_W`, `EYE_H`, `EYE_SPACING`, `EYE_CY`. `EYE_ROUNDNESS` 100 gives pills or circles, lower values give rounded squares, 0 gives sharp rectangles.
- Mouth, motion, text and progress bar positions are in the same file.

The current shapes are a placeholder set (rounded plate, pill eyes, thin arc mouth). They are not
yet matched to the Grok Bot shapes from the app. Once there is a reference, update the values
above, or replace the drawing in `renderFace()` in `include/face_render.h` if the shapes need new primitives.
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


## Expressions and the motion layer

Drawing lives in `firmware/include/face_render.h`. It only touches the GFX canvas, so the same code
builds for the board and for the desktop preview in `tools/sim/`.

Each frame is built in layers. The motion layer moves the plate and face together. The face is
described by a `Face` struct with numbers for each eye (size, offset, top lid, lid tilt, cheek
push-up, brow height and tilt) and for the mouth (width, opening, slant). `buildFace()` fills it
in per state, and the renderer eases every number toward its target each frame, so one face
blends into the next. Discrete parts (eye kind, mouth kind, sweat drop, "?" glyph, catchlights)
switch at once.

How each Bateman face is built

- `oooh` is a keyframed 3.6 s sequence that replays every 6 s. Brows fade in and climb, the eyes
  grow 22 percent, the mouth goes from a flat line to a tall O, the head leans back and tilts,
  then a slow nod forward and settle.
- `smug` uses heavy top lids with a slight upward inner tilt, a cheek push on one eye and a half
  smile that only lifts on one side.
- `stare` tilts both lids down toward the nose, adds low frowning brows, turns blinking and
  breathing off and pushes the eyes in over 3 s.
- `grin` pushes both cheeks up into the eyes, raises the brows a little too far and shows a
  rounded row of teeth with a small tremble.
- `nervous` shrinks the eyes and darts them side to side, tilts the brows up in the middle and
  drips a sweat drop down the right temple.
- `blank` flattens the lids, dims the eyes toward the plate colour, stops breathing and blinks
  about once every 9 s.
- `excited` grows the eyes with two catchlights each, raises the brows and opens the smile.
- `smirk` raises one brow high with a periodic twitch, narrows the other eye and uses the
  lopsided smile.
- `confused` raises one brow, shrinks and lids the other eye, slants the mouth and floats a
  small "?" built from an arc, a stem and a dot.

Motion timings are in `config.h` (`WHOOSH_S`, `WHOOSH_OVERSHOOT`, `SLIDE_S`, `SLIDEOUT_S`,
`SHAKE_S`, `BOUNCE_S`, `LEAN_S`, `NOD_S`). The whoosh uses an ease-out-back curve, so it passes
its resting spot and settles back. While it moves fast, two faded ghost plates and five speed
lines trail behind it. The slide-out winds up slightly to the left, then accelerates off to the
right, and the next state slides in once it is gone.

Idle has its own small motions. The blink comes every 2.8 to 6.5 s, a sideways glance every
5 to 11 s (`GLANCE_*`) and a slow breathing bob.

### Redraws

The frame is still drawn into one off-screen 280x240 canvas (131 KB) and pushed to the panel,
so the screen never shows a half-drawn frame. The push now hashes each 10-row band and only
sends bands that changed since the last frame, which cuts SPI traffic when text, the progress
bar or large parts of the plate are still.

### Preview without a board

```bash
python3 tools/sim/render_previews.py /tmp/grokface-previews
```

This builds `tools/sim/sim.cpp` against Adafruit GFX with g++, runs the real `face_render.h`,
and writes a GIF per state, a few sequences (`tour_bateman.gif`,
`seq_excited_whoosh_slideout.gif`, `seq_compact_text.gif`), filmstrips and `contact_sheet.png`.
Needs g++, git and Pillow.

## Wi-Fi (firmware 0.3.0, fixed in 0.3.1)

Wi-Fi is off until a network is saved, so a board that never runs `wifi setup` behaves like 0.2.0 on USB.

- `./grokface wifi setup` sends `{"cmd":"wifi_set","ssid","pass","host","token"}` over USB. The board stores them with Preferences (NVS namespace `grokface`), which survives reflashing. `wifi_forget` clears it.
- On boot with a saved network the board shows `thinking` with "Joining Wi-Fi", then `done` with `<host>.local` and the IP for 15 s, or `confused` with the reason after 20 s. It retries every 30 s. These screens are skipped if a host already sent a face.
- A dim Wi-Fi mark sits in the top right corner while a saved network is not joined (blinking while joining, slashed after a failure).
- mDNS name `<host>.local` (default `grokface`), service `_http._tcp` port 80.
- HTTP on port 80. `POST /cmd` takes one JSON object and replies with the same JSON USB would print (HTTP 200 when `ok`, 400 otherwise, 401 on a bad token). Form fields and query strings work too (`/cmd?state=done&text=Hi`). `GET /status` is ping plus `wifi` and `last_event`. `GET /` is a page with a button per face. CORS is open.
- Token, if set, goes in `X-Grokface-Token` or `?token=`. `GET /status` and `GET /` do not need it.
- `wifi_set` and `wifi_forget` are refused over HTTP (`usb_only`).
- Events (`tap`, `shake`, `boot_short`, `wifi`) still only go to USB.
- Modem sleep is off so requests answer quickly. The board draws a bit more power on Wi-Fi.

### 0.3.1 timer fix

0.3.0 read `millis()` once at the top of `loop()` and then handled USB and HTTP commands. A command that set a face after that read made `stateSince` newer than `now`, so `now - stateSince` wrapped to about 49 days and `checkTimeouts()` sent the face straight back to idle with its text cleared. HTTP requests take a few ms, so it hit nearly every face sent over Wi-Fi. USB was hit only when a millisecond ticked during parsing. Motions survived because they do not go through the hold timer. Fixed by reading the clock again after the command handlers and by `elapsedOver()` in `include/timing.h`, which treats a negative elapsed time as zero. `ping` and `GET /status` now report the on-screen `text`, and `./grokface check` confirms faces stay put.

### 0.3.2 buzzer and vibration motor

The board has a passive buzzer (B1) on GPIO42, switched by an 8050 NPN transistor (Q6) through a 1K resistor, with a 4.7K pull-down and a flyback diode. It needs a square wave, so the firmware drives it with LEDC on its own channel and timer, away from the backlight. The pin always ends low, because a buzzer left on draws current all the time and heats the regulator.

Patterns play in a small FreeRTOS task, so step timing does not wait on frame drawing. A newer buzz replaces one that is playing. Taps on the case are ignored while a buzz plays and for 250 ms after, so the buzz does not register as a tap.

| Message | Meaning |
|---|---|
| `{"cmd":"buzz","pattern":"double"}` | play a pattern. `tap`, `chirp`, `double`, `alert`, `long`, `hello`. Aliases `done`, `needs_you`, `waiting_on_you`, `error` |
| `{"cmd":"buzz","hz":2700,"ms":150}` | one tone, 200 to 8000 Hz, 10 to 2000 ms |
| `{"cmd":"buzz","pattern":"stop"}` | stop |
| `{"cmd":"buzz_config","volume":40,"haptic":true}` | volume 0 to 100 (0 mutes) and motor on or off, saved in NVS namespace `gfbuzz`. `wifi_forget` does not clear it |
| `{"state":"done","text":"...","buzz":"chirp"}` | a face and a buzz in one message. Also works next to a motion |

`ping` and `GET /status` report `"buzz":{"volume":100,"haptic":true,"haptic_hw":false,"ready":true}`. An unknown pattern replies `unknown_buzz`. Firmware older than 0.3.2 replies `unknown_cmd`.

Volume sets the duty of the square wave, from silent up to 50 percent, where a passive buzzer is loudest. The buzzer is loudest near 2.7 kHz.

#### Adding a vibration motor

The board has no motor, so the buzzer is the only physical feedback until one is added. The firmware is ready for one on any free GPIO. Set `PIN_HAPTIC` in `include/board_pins.h`, or build with `-D PIN_HAPTIC=18`. The motor then runs during every tone step of a pattern, at `HAPTIC_DUTY` with 20 kHz PWM so it does not whine.

Free pins are on the 12-pin P2 header. Pin 1 GPIO18, pin 2 GPIO17, pin 3 GPIO16, pin 4 GPIO3, pin 5 GPIO2, pins 6 and 7 the shared I2C bus, pins 8 and 9 the UART, pin 10 3V3, pin 11 GND, pin 12 VBUS. Check pin 1 against the Waveshare pinout for your board revision before wiring.

A GPIO cannot power a motor. Use one of these.

- Easiest. A vibration motor module with its own driver, such as the DFRobot Gravity Vibration Module (DFR0440). VCC to P2 pin 10 (3V3), GND to pin 11, signal to pin 1 (GPIO18).
- Smallest. A 10 mm 3 V coin motor (for example Adafruit 1201), an AO3400 logic-level N-channel MOSFET, a 1N5819 or 1N4148 diode, a 100 ohm gate resistor and a 100K pull-down. Motor red to 3V3, motor black to the MOSFET drain, source to GND, gate to GPIO18 through 100 ohm with 100K from gate to GND, and the diode across the motor with its stripe on the 3V3 side.

A coin motor draws about 60 to 90 mA. The 3V3 rail handles that, but use VBUS (5 V) with a 3 V rated driver module if the board browns out. Stick the motor to the inside of the case floor or side wall with foam tape. The case has no mount for it yet, so check the fit before printing changes.

### 0.3.3 motion sensor after a flash

After flashing 0.3.2 the board reported `"imu":false,"imu_who":255`, and taps and shakes did nothing. A plain reset of the same firmware brought the sensor back with `"imu_who":5`, so the buzzer code was not the cause. The firmware read the QMI8658 WHO_AM_I register once at boot and stopped the motion task for good if that one read failed. Flashing resets the chip while the old firmware is reading the sensor 500 times a second, and the sensor can be left part way through a byte.

0.3.3 clocks the I2C bus free and sends a STOP before starting, soft resets the sensor (register 0x60, value 0xB0) when it does not answer, and keeps asking every 200 ms for ten tries and then every 5 s. `ping` reports `imu_tries`, which is 1 on a normal boot.

The same release lets Arduino core 3 and newer pick a free LEDC channel for the buzzer. On those cores the backlight already holds channel 0, and 0.3.2 put the buzzer on the same channel. The Mac builds with core 2, where the backlight sits on channel 7, so that board was not affected.

### 0.3.4 buzzer default volume

On the first 0.3.3 board the buzzer never made a sound over Wi-Fi or USB, although every command was acknowledged. The hardware was fine. A diagnostic build (`pio run -e diag -t upload`) played the same pin with bit-bang and LEDC at 50 percent duty and both were audible. Reading the LEDC registers 30 ms after a normal buzz (`pio run -e buzzdebug -t upload`) showed the right pin routing (signal 73, channel 0), frequency and duty, so the normal path drives the tone correctly.

The difference was the volume. The board had never saved a volume, so every boot used the default of 60, which is a 30 percent duty cycle. The buzzer is loudest at 50 percent, and at 30 percent through its driver it could not be heard. The default is now 100 (50 percent duty). The saved-volume lookup also opens the `gfbuzz` namespace read-write, so a board that never saved a volume no longer logs `nvs_open failed: NOT_FOUND` at boot. A volume saved with `buzz_config` still wins. Quiet one-liner for a quieter desk: `./grokface buzz volume 70`.

Build flags: `-D GROKFACE_BEEP_DIAG` (env `diag`) plays five labelled beep phases at boot and on `{"cmd":"beep_diag"}`. `-D BUZZ_DEBUG` (env `buzzdebug`) prints the LEDC readout for every tone step. The default env has neither.

