# Reference

[Back to the guide](README.md)

Everything the host CLI, the faces and the board protocol can do, in one place.

## Host CLI

Run these from the `host` folder after the getting started steps.

```bash
./grokface idle
./grokface thinking "Reading the brief"
./grokface working "Drafting" --progress 40
./grokface waiting_on_you "Need your OK"
./grokface done "Brief sent"
./grokface error "Sync failed"
./grokface sleeping
./grokface celebrate
./grokface oooh
./grokface excited "Deal closed"
./grokface smug --motion lean
./grokface motion shake
./grokface brightness 120
./grokface demo
./grokface tour
./grokface flash
./grokface monitor
./grokface serve
./grokface wifi setup
./grokface wifi status
./grokface --host grokface.local excited
```

Options are `--progress 0..100`, `--ttl SECONDS`, `--motion NAME`, `--exit slideout`, `--port PATH`, `--direct` and `--force`. `--force` closes a PlatformIO monitor that holds the port without asking. `flash --dry-run` builds without uploading. `tour` plays the Bateman set one face at a time. `serve` opens an HTTP bridge on 127.0.0.1 port 8787 and owns the serial port while it runs. When `serve` is running, the other commands go through it. `--host NAME` or `GROKFACE_HOST` sends any face command straight to the board over Wi-Fi, `--token` or `GROKFACE_TOKEN` adds the token if you set one, and `--usb` uses the cable even when `GROKFACE_HOST` is set. `host/test/run.sh` runs the CLI against a pretend board, so you can check changes to it without hardware. `firmware/test/run.sh` runs the firmware timer test on your computer.

### Faces

Each state holds for a while and then the face goes back to idle on its own. Pass `--ttl` to hold a state longer. After 20 minutes of idle the face goes to sleep.

| State | Aliases | Look | Default motion | Holds for |
| --- | --- | --- | --- | --- |
| `idle` | | Pill eyes, small smile, blinks, glances and breathes | none | until sleep |
| `thinking` | | Eyes up and to the side, thought dots | none | 5 min |
| `working` | | Narrowed eyes scanning, moving bar | none | 5 min |
| `waiting_on_you` | `waiting` | Wide eyes, small O, pulsing edge | none | 30 min |
| `done` | `happy` | The celebrate beat, then happy arcs | none | 20 s |
| `celebrate` | `nice` | Smirk, pucker, smug smile | none | 20 s |
| `error` | | X eyes, wavy mouth | shake | 5 min |
| `sleeping` | `sleep` | Closed eyes, zzz, dim backlight | none | until woken |
| `confused` | `huh`, `what` | One brow up, uneven eyes, slanted mouth, "?" | none | 60 s |
| `oooh` | `ooh`, `impressed`, `bateman` | Brows climb, eyes widen, mouth rounds to an O, lean back, nod | built in | 20 s |
| `smug` | `halfsmile` | Heavy lids, one-sided half smile, slow tilt | none | 60 s |
| `stare` | `intense`, `glare` | Hard lids, low brows, no blinking, slow push in | none | 60 s |
| `grin` | `card`, `business_card` | Cheeks pushed up, teeth, brows too high, tremble | bounce | 20 s |
| `nervous` | `sweat` | Worried brows, darting eyes, wavy mouth, sweat drop | none | 60 s |
| `blank` | `dead`, `dead_eyes` | Flat lids, dimmed eyes, no breathing, rare blink | none | 60 s |
| `excited` | `hype`, `wow` | Big eyes with catchlights, brows up, open smile | whoosh in, slide out | 20 s |
| `smirk` | `eyebrow`, `brow` | One brow way up, other eye narrowed, lopsided smile | none | 60 s |

The expression set is modeled on Patrick Bateman's best known reaction faces in American Psycho. Every face is drawn from simple shapes in the firmware. No images from the film are used.

### Motions

Motions are a layer on top of any face. Send one with a state, or on its own to move the face that is showing.

| Motion | What it does |
| --- | --- |
| `whoosh` | Slides in from off screen on the left, overshoots and settles, with speed lines and ghost trails |
| `slide` | Gentle slide in from the left, no overshoot |
| `shake` | Quick side to side shake that dies out |
| `bounce` | A few hops that get smaller |
| `lean` | Leans back and to the side, then returns |
| `nod` | A slow nod |
| `none` | No entry motion |

`--exit slideout` makes the face slide off to the right when the next state arrives, and the next face slides in. `excited` does this by default. Idle also has small motions of its own, a blink, a sideways glance every few seconds and a slow bob.

Preview GIFs and a contact sheet can be built on any Linux or Mac with g++ and Pillow, using the real drawing code. Add `--docs` to refresh the gallery GIFs in `faces/`.

```bash
python3 tools/sim/render_previews.py /tmp/grokface-previews
```

## Serial and Wi-Fi protocol

Newline-delimited JSON at 115200 over USB CDC. Over Wi-Fi, POST one of the same JSON objects to `http://grokface.local/cmd`.

```json
{"state":"working","text":"Drafting","progress":40,"ttl":120}
{"state":"excited","motion":"whoosh","exit":"slideout"}
{"motion":"shake"}
{"cmd":"ping"}
{"cmd":"brightness","value":180}
{"cmd":"wifi_status"}
{"cmd":"wifi_scan"}
{"cmd":"wifi_set","ssid":"Home","pass":"...","host":"grokface","token":""}
{"cmd":"wifi_forget"}
{"cmd":"buzz","pattern":"double"}
{"cmd":"buzz_config","volume":40}
{"state":"done","text":"Shipped","buzz":"chirp"}
```

States and aliases are in the table above. `motion` and `exit` are optional. Replies look like `{"ok":true,"ack":"working"}`. The board also sends event lines for button and motion input, and for Wi-Fi joining or dropping, over USB only. Over Wi-Fi, `GET /status` shows the last event. `wifi_set` and `wifi_forget` only work over USB. Full details are in [firmware notes](firmware-notes.md).

## Buzzer

The board has a small buzzer. Firmware 0.3.2 or newer can play patterns on it, on their own or together with a face.

```bash
./grokface buzz test              # plays every pattern with a label, then a face with a buzz
./grokface buzz double            # tap, chirp, double, alert, long, hello
./grokface done "Shipped" --buzz chirp
./grokface buzz volume 30         # 0 mutes it, saved on the board
```

`chirp` means a task finished, `double` means something needs you and `alert` means something failed. The board has no vibration motor. The firmware supports one on a spare pin, and [firmware notes](firmware-notes.md) lists the parts and wiring.

## Driving the board directly

Anything that can make a web request can drive the face. Send the same JSON the USB cable uses to `/cmd`.

```bash
curl -X POST http://grokface.local/cmd \
  -H 'Content-Type: application/json' \
  -d '{"state":"working","text":"Drafting the brief","progress":40}'
```

Add `-H 'X-Grokface-Token: mysecret'` if you set a token. The reply is the same line USB prints, such as `{"ok":true,"ack":"working","progress":40}`. `GET /status` returns the current face, the Wi-Fi details and the last button or tap event. A plain link works too, for example `http://grokface.local/cmd?state=excited&text=Hi`.

## Finding the board

- The name is `grokface.local` unless you picked another with `--name`. Macs and iPhones find `.local` names on their own. Windows 10 and newer usually do. Linux needs Avahi, which most desktop versions include.
- The number address shows on the screen for 15 seconds after the board joins. With the cable plugged in, `./grokface wifi status` prints it at any time. Your router's list of connected devices shows it too, under the name `grokface`.
- If the name stops working, use the number address. To keep it from changing, reserve it for `grokface` in your router settings (often called a DHCP reservation).

## Watching what the board says

```bash
./grokface monitor
```

This shows every line the board sends, such as replies and button presses. Press Control+C to stop it. That is the Control key at the bottom left of the keyboard, not Command. Command+C only copies text and leaves the monitor running. While a monitor runs, other commands cannot reach the board. grokface tells you when that happens and offers to close a PlatformIO monitor for you.

## Interactions

| Input | Result |
| --- | --- |
| BOOT short press | Happy bounce |
| BOOT long press | Steps through four brightness levels |
| One tap on the case | Wakes the face |
| Two taps | Feed, which plays the celebrate motion |
| Shake | Dizzy eyes for a couple of seconds |

With the relay in status board mode, a tap on a needs-you or error face also tells the relay you saw it. Grokky says "Got it" and moves on. See [step 7](07-relay.md#tap-to-ack).

The motion sensor thresholds are untuned. They are first guesses and were set before the case was printed. If taps are missed or desk bumps trigger the face, adjust the `IMU_*` values in `firmware/include/config.h`.
