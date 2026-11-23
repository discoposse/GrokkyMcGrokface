# GrokkyMcGrokFace

A Grok Bot status face that lives on an ESP32 watch screen inside a tiny 3D-printed Macintosh. A host program sends status over USB serial and the face reacts. It looks busy while work runs, worried when something needs you, and pleased when a task finishes. You can poke it, tap it and shake it too.

The board is a Waveshare ESP32-S3-LCD-1.69 (V2, no touch) with a 240x280 screen, run in landscape at 280x240. The case is a remix of whosdadog's Working Macintosh Mini.

## Repo layout

- `firmware/` PlatformIO project for the board
- `host/` Node CLI and a small local HTTP bridge
- `case/` print files (`stl/`), renders (`previews/`) and build scripts (`scripts/`)
- `docs/` firmware notes and the fit check results

## Hardware

- Waveshare ESP32-S3-LCD-1.69, the version without touch. Amazon listing (Waveshare brand, no touch, ESP32-S3R8, QMI8658 IMU) https://www.amazon.com/dp/B0D9PTZ5DY and Waveshare's own page https://www.waveshare.com/esp32-s3-lcd-1.69.htm
- UGREEN 90 degree USB-C adapter, 3 pack https://www.amazon.com/dp/B0FNCT8NS7
- A USB-C cable with a short plug boot. The boot must be no larger than 12 x 8 mm and 22 mm long, and the cord about 4 mm thick.
- One M2 x 6 mm screw for the front plate, plus M2 screws for the board carrier

The Amazon listing does not say V2 anywhere. The board in this build is a V2 unit (QFN56, rev 0.2). Check the revision on yours, because pins can differ between board versions. The firmware pin map is in `firmware/include/board_pins.h`.

## Printing the case

Files are in `case/stl/`. Print these.

- `Mac_Mini_grokface_s145_ugreen_buttons.stl` (body)
- `Plunger_BOOT_s145_ugreen_buttons.stl` and `Plunger_PWR_s145_ugreen_buttons.stl`
- `Front_Plate_grokface_plain_s145_ugreen.stl`, or the `_LED_` version for a light slot
- `Carrier_grokface_169_s145_ugreen.stl`

Settings

- Body with 4 walls, because the wall by the plungers is thin
- Plungers tip up, 5 mm brim, no supports, 0.2 mm layers, 4 walls, high infill
- If the plungers stick, sand the stem lightly or scale them to 98 percent in X and Y

The UGREEN cradle was sized from the product listing, not from a measured part. Put calipers on your adapter and print the carrier first, since it is small and quick. Print the plungers and test them in the body before printing the carrier and plate.

## Assembly order

1. Turn the body upside down.
2. Push each plunger in from inside, stem first, until the flange seats.
3. Fit the adapter to the board, screw the board to the carrier and plug in the cable.
4. With the body still upside down, slide the carrier in from the front. Do not force it.
5. Fit the front plate and the M2 x 6 screw.
6. Turn the Mac upright. Each plunger drops onto its switch.

More detail is in `case/BUILD_NOTES.txt`.

## Buttons

Verified on a real board, facing the Mac from the front.

- PWR is on the right. Its plunger sits just below the case top, so use a pen tip.
- BOOT is in the middle. Its plunger stands 1 mm proud, so use a finger.
- RST is on the left. It is sealed inside with no plunger.

## Flashing

Install PlatformIO, plug the board in over USB-C, then run the following in `firmware/`.

```bash
pio run -t upload
pio device monitor
```

If the upload cannot connect, hold BOOT, tap RST, release BOOT and upload again.

Orientation is set by `LCD_ORIENTATION` in `firmware/include/board_pins.h`. The default is 0x68, which puts the USB port at the bottom of the picture. This is how the board sits in the case. Use 0xA8 if you want the USB port on top, for example on a bench with no case.

## Host CLI

```bash
cd host && npm install
./grokface idle
./grokface thinking "Reading the brief"
./grokface working "Drafting" --progress 40
./grokface waiting_on_you "Need your OK"
./grokface done "Brief sent"
./grokface error "Sync failed"
./grokface sleeping
./grokface celebrate
./grokface ping
./grokface brightness 120
./grokface serve
```

Options are `--progress 0..100`, `--ttl SECONDS`, `--port PATH` and `--direct`. `serve` opens an HTTP bridge on 127.0.0.1 port 8787 and owns the serial port while it runs.

## Serial protocol

Newline-delimited JSON at 115200 over USB CDC.

```json
{"state":"working","text":"Drafting","progress":40,"ttl":120}
{"cmd":"ping"}
{"cmd":"brightness","value":180}
```

States are `idle`, `thinking`, `working`, `waiting_on_you`, `done`, `error`, `sleeping` and `celebrate`. Replies look like `{"ok":true,"ack":"working"}`. The board also sends event lines for button and motion input. Full details are in `docs/firmware-notes.md`.

## Interactions

| Input | Result |
| --- | --- |
| BOOT short press | Happy bounce |
| BOOT long press | Steps through four brightness levels |
| One tap on the case | Wakes the face |
| Two taps | Feed, which plays the celebrate motion |
| Shake | Dizzy eyes for a couple of seconds |

The motion sensor thresholds are untuned. They are first guesses and were set before the case was printed. If taps are missed or desk bumps trigger the face, adjust the `IMU_*` values in `firmware/include/config.h`.

## Licenses

- Firmware, host, scripts and docs are MIT, see `LICENSE`.
- Everything in `case/stl` and `case/previews` is CC BY-NC-SA 4.0, see `case/LICENSE`. It is a remix of "Working Macintosh Mini" by whosdadog (https://www.thingiverse.com/thing:7404989). Non-commercial use only, credit required, and changes must be shared under the same license.
