<p align="center">
  <img src="docs/welcome.gif" width="560" alt="Grokky McGrokface whooshes in, raises its eyebrows and says HI! I'm Grokky McGrokface">
</p>

<h1 align="center">Grokky McGrokface</h1>

<p align="center">A Grok Bot status face with eyebrows, living in a tiny 3D-printed Macintosh.<br>
It looks busy while work runs, worried when something needs you, and pleased when a task finishes.</p>

## About

Frank Zappa was wisely quoted saying "The computer can't tell you the emotional story. It can give you the exact mathematical design, but what's missing is the eyebrows". To solve for this, I've created Grokky McGrokface.

This project can be used to build a Grok Bot status face that lives on an ESP32 watch screen inside a tiny 3D-printed Macintosh. A host program sends status over USB serial or Wi-Fi and the face reacts. You can poke it, tap it and shake it too.

The board is a Waveshare ESP32-S3-LCD-1.69 (V2, no touch) with a 240x280 screen, run in landscape at 280x240. The case is a remix of whosdadog's Working Macintosh Mini.

## Repo layout

- `firmware/` PlatformIO project for the board
- `host/` Node CLI and a small local HTTP bridge, and `host/relay/` for Grok Bot activity and the MCP server
- `case/` print files (`stl/`), renders (`previews/`) and build scripts (`scripts/`)
- `docs/` firmware notes, the fit check results and the gallery GIFs in `docs/faces/`
- `tools/sim/` desktop preview of the face drawing code
- `tools/welcome/` the script that draws `docs/welcome.gif` at the top of this page

## Hardware

- Waveshare ESP32-S3-LCD-1.69, the version without touch. Amazon listing (Waveshare brand, no touch, ESP32-S3R8, QMI8658 IMU) https://link.amazon/B06v1Vqt2 (affiliate link) and Waveshare's own page https://www.waveshare.com/esp32-s3-lcd-1.69.htm
- UGREEN 90 degree USB-C adapter, 3 pack https://link.amazon/B0dacsdOi (affiliate link)
- A USB-C cable with a short plug boot. The boot must be no larger than 12 x 8 mm and 22 mm long, and the cord about 4 mm thick.
- Two M2 x 8 mm screws for the front plate. M2 x 10 grips better if you have them.
- One M2 x 6 mm screw and one M2 heat set insert (3 x 3.5 mm) that hold the carrier to the floor, plus M2 screws that hold the board to the carrier

The Amazon links for the display board and the USB-C adapter above are affiliate links. As an Amazon Associate I earn from qualifying purchases, at no extra cost to you.

The Amazon listing does not say V2 anywhere. The board in this build is a V2 unit (QFN56, rev 0.2). Check the revision on yours, because pins can differ between board versions. The firmware pin map is in `firmware/include/board_pins.h`.

## Getting started

These steps get the face running from a Mac. You type the commands in the Terminal app, which is in Applications, then Utilities. Copy one line at a time, paste it into Terminal and press Return.

### 1. Get the code

This puts the firmware for the board and the program that controls it on your Mac.

```bash
cd ~/Documents
git clone https://github.com/discoposse/GrokkyMcGrokface.git GrokkyMcGrokFace
cd GrokkyMcGrokFace/host
```

If the Mac offers to install developer tools when you run `git`, click Install and run the line again.

### 2. Install the tools

Node.js runs the control program. PlatformIO turns the firmware into a file the board understands and copies it onto the board. With Homebrew, one line installs both.

```bash
brew install node platformio
```

No Homebrew? Get Node.js from https://nodejs.org and run `./grokface flash` once, which prints the PlatformIO install line for you.

Then download the small library the control program uses to talk over USB. You only do this once.

```bash
npm install
```

### 3. Plug in the board

Use a USB-C cable that carries data. Some cables only charge. Check that the Mac sees the board.

```bash
./grokface list
```

One line should end in `303a 1001 Espressif`. That is the board.

### 4. Put the firmware on the board

```bash
./grokface flash
```

This builds the firmware, closes a serial monitor if one is holding the board, copies the firmware over, waits for the board to restart and checks that it answers. The first run downloads build tools and takes a few minutes. When it works you see a line like `All set. GrokkyMcGrokFace is running firmware 0.3.1`. Run it again after you update the code with `git pull`.

To check that everything builds without touching the board, run `./grokface flash --dry-run`.

### 5. Change the face

```bash
./grokface excited
./grokface oooh
./grokface tour
```

The full list of faces and motions is under Host CLI below.

### 6. Use it over Wi-Fi (optional)

The board has Wi-Fi built in, so once it knows your network you can change the face from any computer or bot in the house, with no cable to the Mac. It still needs power from a USB-C cable or charger. USB control keeps working the same as before.

Wi-Fi needs firmware 0.3.0 or newer, so run `./grokface flash` first if you have not since updating the code. Then, with the board still plugged into the Mac, run this.

```bash
./grokface wifi setup
```

It lists the networks the board can see. Type the number of yours, then the Wi-Fi password. The password does not show on screen while you type. It is saved on the board itself and never in this code or on GitHub. The board shows `Joining Wi-Fi`, and then a happy face with its address, such as `grokface.local` and `192.0.2.42`, for a few seconds. The setup command checks that your Mac can reach the board and prints the exact command to try next. For example

```bash
./grokface --host grokface.local excited "Hello over Wi-Fi"
```

To skip typing `--host` every time, set it once for the Terminal window. Add the same line to `~/.zshrc` to keep it for good.

```bash
export GROKFACE_HOST=grokface.local
./grokface oooh
./grokface --usb done      # send over the cable anyway
```

You can also open http://grokface.local in Safari or any browser on the same Wi-Fi. The page has a button for every face and motion.

Other Wi-Fi commands, run from the `host` folder.

```bash
./grokface wifi status     # is it on Wi-Fi, and at what address (add --host to ask over Wi-Fi)
./grokface wifi scan       # the networks the board can see
./grokface wifi forget     # erase the saved network and turn Wi-Fi off (over USB)
./grokface check           # send three faces and confirm each one stays on screen (add --host for Wi-Fi)
```

Running `wifi setup` again replaces the saved network. Flashing new firmware keeps it.

#### More than one face, or a token

Give each board its own name with `./grokface wifi setup --name office`, and it answers at `office.local`. To stop other people on your network from changing the face, add a token, which is a short password you make up.

```bash
./grokface wifi setup --token mysecret
./grokface --host grokface.local --token mysecret done
```

Or set `export GROKFACE_TOKEN=mysecret`. Only commands that change the face need it. Changing the Wi-Fi network always needs the USB cable, so nobody can do it over the network.

#### For bots and scripts

Anything that can make a web request can drive the face. Send the same JSON the USB cable uses to `/cmd`.

```bash
curl -X POST http://grokface.local/cmd \
  -H 'Content-Type: application/json' \
  -d '{"state":"working","text":"Drafting the brief","progress":40}'
```

Add `-H 'X-Grokface-Token: mysecret'` if you set a token. The reply is the same line USB prints, such as `{"ok":true,"ack":"working","progress":40}`. `GET /status` returns the current face, the Wi-Fi details and the last button or tap event. A plain link works too, for example `http://grokface.local/cmd?state=excited&text=Hi`.

#### Finding the board

- The name is `grokface.local` unless you picked another with `--name`. Macs and iPhones find `.local` names on their own. Windows 10 and newer usually do. Linux needs Avahi, which most desktop versions include.
- The number address shows on the screen for 15 seconds after the board joins. With the cable plugged in, `./grokface wifi status` prints it at any time. Your router's list of connected devices shows it too, under the name `grokface`.
- If the name stops working, use the number address. To keep it from changing, reserve it for `grokface` in your router settings (often called a DHCP reservation).

### Watching what the board says

```bash
./grokface monitor
```

This shows every line the board sends, such as replies and button presses. Press Control+C to stop it. That is the Control key at the bottom left of the keyboard, not Command. Command+C only copies text and leaves the monitor running. While a monitor runs, other commands cannot reach the board. grokface tells you when that happens and offers to close a PlatformIO monitor for you.

## If something goes wrong

- `No board found` means the Mac does not see the board. Try another USB-C cable, plug it straight into the Mac and run `./grokface list` again.
- `is being used by ...` names the program that has the board open. For a PlatformIO monitor, answer `y` to close it, or add `--force` to the command. For anything else, quit that program and try again.
- `PlatformIO is not installed` means step 2 is not done. The message shows the install line.
- `could not talk to the board to copy the firmware` means the board needs download mode. Hold BOOT, press and release RST, let go of BOOT and run `./grokface flash` again. In the case, BOOT is the middle plunger. RST is sealed inside on the left, so either open the case or unplug and replug the cable while holding BOOT.
- `did not answer yet` after a flash usually clears if you unplug the cable, plug it back in and run `./grokface ping`.
- `command not found` or `No such file` means Terminal is in the wrong folder. Run `cd ~/Documents/GrokkyMcGrokFace/host` first.
- `serialport module missing` means `npm install` has not run in the `host` folder.
- `timeout waiting for ack from device` means the board is not running the face firmware. Run `./grokface flash`.
- If `./grokface ping` shows the new state but the screen looks the same, run `./grokface brightness 255`, then unplug and replug the board.
- Still stuck? Run `GROKFACE_DEBUG=1 ./grokface ping` and send the output to whoever helps you.

### Wi-Fi problems

- The board only joins 2.4 GHz Wi-Fi. It cannot see 5 GHz networks. If `wifi setup` does not list your network, your router may broadcast only 5 GHz under that name, or use one name for both bands with a setting that hides 2.4 GHz. Turn on 2.4 GHz in the router app, or pick a 2.4 GHz network from the list. Networks that need a sign-in web page, like hotels and cafes, do not work.
- A confused face that says `Wi-Fi password?` means the password was wrong. Run `./grokface wifi setup` again. Capital letters count.
- `Can't find Wi-Fi` means the board does not see the network. Move it closer to the router or check the 2.4 GHz point above.
- A small Wi-Fi mark in the top right corner means the board has a network saved but is not on it right now. It blinks while joining and has a slash through it after a failed try. It tries again every 30 seconds on its own.
- `Could not find grokface.local` means your computer cannot look up the name. Use the number address from the screen or from `./grokface wifi status`. On a Mac, check that the Mac is on the same Wi-Fi network as the board, not a guest network and not only on a VPN. A VPN can block local names. Turn it off and try again.
- `did not answer` means the board is on the network but your computer cannot reach it. Many routers keep devices apart on guest networks, and some mesh systems do it on the main network too. Look for a setting called client isolation, AP isolation or device isolation and turn it off, or move the board and the computer to the same non-guest network.
- `wants a token` means the board was set up with a token. Add `--token` or set `GROKFACE_TOKEN`. To drop the token, run `./grokface wifi setup` again without `--token`.
- If the face moves but does not change, or the text never shows, the board runs 0.3.0, which had a timer bug that sent new faces straight back to idle. Run `./grokface flash`, then `./grokface check --host grokface.local`.
- To start over, run `./grokface wifi forget` with the cable plugged in, then `./grokface wifi setup`.

## Gallery

These GIFs come from the same drawing code as the firmware (`firmware/include/face_render.h`), rendered on a desktop with `tools/sim`. They match what the board shows at 280x240.

### Face GIFs

| | | |
| --- | --- | --- |
| <img src="docs/faces/idle.gif" width="210" alt="idle"><br>`idle`<br>`./grokface idle` | <img src="docs/faces/thinking.gif" width="210" alt="thinking"><br>`thinking`<br>`./grokface thinking` | <img src="docs/faces/working.gif" width="210" alt="working"><br>`working`<br>`./grokface working` |
| <img src="docs/faces/waiting_on_you.gif" width="210" alt="waiting_on_you"><br>`waiting_on_you`<br>`./grokface waiting_on_you` | <img src="docs/faces/done.gif" width="210" alt="done"><br>`done`<br>`./grokface done` | <img src="docs/faces/celebrate.gif" width="210" alt="celebrate"><br>`celebrate`<br>`./grokface celebrate` |
| <img src="docs/faces/error.gif" width="210" alt="error"><br>`error`<br>`./grokface error` | <img src="docs/faces/sleeping.gif" width="210" alt="sleeping"><br>`sleeping`<br>`./grokface sleeping` | <img src="docs/faces/confused.gif" width="210" alt="confused"><br>`confused`<br>`./grokface confused` |
| <img src="docs/faces/oooh.gif" width="210" alt="oooh"><br>`oooh`<br>`./grokface oooh` | <img src="docs/faces/smug.gif" width="210" alt="smug"><br>`smug`<br>`./grokface smug` | <img src="docs/faces/stare.gif" width="210" alt="stare"><br>`stare`<br>`./grokface stare` |
| <img src="docs/faces/grin.gif" width="210" alt="grin"><br>`grin`<br>`./grokface grin` | <img src="docs/faces/nervous.gif" width="210" alt="nervous"><br>`nervous`<br>`./grokface nervous` | <img src="docs/faces/blank.gif" width="210" alt="blank"><br>`blank`<br>`./grokface blank` |
| <img src="docs/faces/excited.gif" width="210" alt="excited"><br>`excited`<br>`./grokface excited` | <img src="docs/faces/smirk.gif" width="210" alt="smirk"><br>`smirk`<br>`./grokface smirk` |  |

### Motion GIFs

| | | |
| --- | --- | --- |
| <img src="docs/faces/motion_whoosh.gif" width="210" alt="whoosh"><br>`whoosh`<br>`./grokface excited --motion whoosh` | <img src="docs/faces/motion_slide.gif" width="210" alt="slide"><br>`slide`<br>`./grokface idle --motion slide` | <img src="docs/faces/motion_slideout.gif" width="210" alt="slideout"><br>`slideout`<br>`./grokface excited --exit slideout` |
| <img src="docs/faces/motion_shake.gif" width="210" alt="shake"><br>`shake`<br>`./grokface motion shake` | <img src="docs/faces/motion_bounce.gif" width="210" alt="bounce"><br>`bounce`<br>`./grokface grin --motion bounce` | <img src="docs/faces/motion_lean.gif" width="210" alt="lean"><br>`lean`<br>`./grokface smug --motion lean` |
| <img src="docs/faces/motion_nod.gif" width="210" alt="nod"><br>`nod`<br>`./grokface motion nod` |  |  |

Rebuild them after changing the drawing code.

```bash
python3 tools/sim/render_previews.py /tmp/grokface-previews --docs
```

## Printing the case

Files are in `case/stl/`. Print these.

- `Mac_Mini_grokface_s145_ugreen_buttons.stl` (body)
- `Plunger_BOOT_s145_ugreen_buttons.stl` and `Plunger_PWR_s145_ugreen_buttons.stl`
- `Front_Plate_grokface_plain_s145_ugreen.stl`, or the `_LED_` version for a light slot
- `Carrier_grokface_169_s145_ugreen.stl`

The plate and body changed on 30 November 2026 so the plate screws to the body. If you printed the case before that, reprint the front plate. You can keep your old body. Fit the new plate and drill a 1.6 mm pilot about 9 mm deep into the body through each of its two screw holes. A new body print has the pilots already.

Settings

- Body with 4 walls, because the wall by the plungers is thin
- Plungers tip up, 5 mm brim, no supports, 0.2 mm layers, 4 walls, high infill
- If the plungers stick, sand the stem lightly or scale them to 98 percent in X and Y

The UGREEN cradle was sized from the product listing, not from a measured part. Put calipers on your adapter and print the carrier first, since it is small and quick. Print the plungers and test them in the body before printing the carrier and plate.

## Assembly order

1. Turn the body upside down.
2. Push each plunger in from inside, stem first, until the flange seats.
3. Fit the adapter to the board, screw the board to the carrier and plug in the cable.
4. With the body still upside down, slide the carrier in from the front. Do not force it. Fix it with the M2 x 6 screw through the slot in the floor.
5. Hook the lower edge of the front plate around the front of the body and press the plate flat.
6. Drive the two M2 x 8 screws in from the front, under the chin, through the plate and into the body. Stop when they feel snug, because they cut their own thread in the plastic.
7. Turn the Mac upright. Each plunger drops onto its switch.

To open the case, take out the two plate screws and pull the plate forward.

More detail is in `case/BUILD_NOTES.txt`.

## Buttons

Verified on a real board, facing the Mac from the front.

- PWR is on the right. Its plunger sits just below the case top, so use a pen tip.
- BOOT is in the middle. Its plunger stands 1 mm proud, so use a finger.
- RST is on the left. It is sealed inside with no plunger. To reach it, take off the front plate, take out the carrier screw and slide the carrier out.

## Flashing by hand

`./grokface flash` is the easy way. If you already use PlatformIO, the same thing by hand is the following, run in `firmware/`.

```bash
pio run -t upload
pio device monitor
```

Quit the monitor with Control+C before you use the host CLI, or the CLI reports that the port is busy.

Orientation is set by `LCD_ORIENTATION` in `firmware/include/board_pins.h`. The default is 0x68, which puts the USB port at the bottom of the picture. This is how the board sits in the case. Use 0xA8 if you want the USB port on top, for example on a bench with no case.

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

Preview GIFs and a contact sheet can be built on any Linux or Mac with g++ and Pillow, using the real drawing code. Add `--docs` to refresh the gallery GIFs in `docs/faces/`.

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

States and aliases are in the table above. `motion` and `exit` are optional. Replies look like `{"ok":true,"ack":"working"}`. The board also sends event lines for button and motion input, and for Wi-Fi joining or dropping, over USB only. Over Wi-Fi, `GET /status` shows the last event. `wifi_set` and `wifi_forget` only work over USB. Full details are in `docs/firmware-notes.md`.

## Buzzer

The board has a small buzzer. Firmware 0.3.2 or newer can play patterns on it, on their own or together with a face.

```bash
./grokface buzz test              # plays every pattern with a label, then a face with a buzz
./grokface buzz double            # tap, chirp, double, alert, long, hello
./grokface done "Shipped" --buzz chirp
./grokface buzz volume 30         # 0 mutes it, saved on the board
```

`chirp` means a task finished, `double` means something needs you and `alert` means something failed. The board has no vibration motor. The firmware supports one on a spare pin, and `docs/firmware-notes.md` lists the parts and wiring.

## Grok Bot activity

`host/relay/` turns your Grok Bot activity into faces and buzzes. It reads the Deskboard Bot status tile where your bots post when a job finishes, fails or needs you, with quiet hours and buzz limits. It can also run an MCP server so Grok Bot agents can set a face, post a status, buzz or read the face. Setup is in `host/relay/README.md`.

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
