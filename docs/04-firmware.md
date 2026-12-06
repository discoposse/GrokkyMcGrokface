# 4. Firmware, flashing and Wi-Fi

[Back to the guide](README.md) · Previous, [wiring](03-wiring-and-buzzer.md) · Next, [the Pi hub](05-pi-hub.md)

Time to give Grokky a personality. You type the commands in Terminal, which lives in Applications, then Utilities. Paste one line at a time and press Return.

## Get the code

```bash
cd ~/Documents
git clone https://github.com/discoposse/GrokkyMcGrokface.git GrokkyMcGrokFace
cd GrokkyMcGrokFace/host
```

If the Mac offers to install developer tools when you run `git`, click Install and run the line again.

## Install the tools

Node.js runs the control program. PlatformIO builds the firmware and copies it to the board. Homebrew installs both in one line.

```bash
brew install node platformio
npm install
```

No Homebrew? Get Node.js from [nodejs.org](https://nodejs.org) and run `./grokface flash` once. It prints the PlatformIO install line for you.

## Plug in and find the board

```bash
./grokface list
```

One line should end in `303a 1001 Espressif`. That is Grokky. If nothing shows, try another cable, because plenty of USB-C cables only charge.

## Flash it

```bash
./grokface flash
```

This builds the firmware, closes any serial monitor that holds the board, uploads, waits for the reboot and checks that the board answers. The first run downloads the build tools and takes a few minutes. Success looks like this.

```text
All set. GrokkyMcGrokFace is running firmware 0.3.4 on /dev/cu.usbmodem101. Try ./grokface excited
```

Your port name may differ. Want to check that it builds without touching the board? Run `./grokface flash --dry-run`.

> [!TIP]
> If the upload cannot talk to the board, put it in download mode. Hold BOOT, press and release RST, let go of BOOT, then run `./grokface flash` again. In the case RST is sealed inside, so hold BOOT (the middle plunger) while you unplug and replug the cable instead.

## Say hello

```bash
./grokface excited "Hello, world"
./grokface tour
```

`tour` plays the whole expression set, one face at a time. Then check that faces stay put the way they should.

```bash
./grokface check
```

`check` sends three faces and confirms each one stays on screen for its full hold. It caught a timer bug in 0.3.0, and it is the first thing I run after every flash.

## Put it on Wi-Fi

The board has Wi-Fi built in. Once it knows your network, anything in the house can change the face, and the cable is only for power.

```bash
./grokface wifi setup
```

It lists the networks the board can see. Type the number of yours, then the password. The password never shows on screen and it is saved on the board only, never in this code. The board shows `Joining Wi-Fi`, then a happy face with its name and address for a few seconds.

> [!IMPORTANT]
> **2.4 GHz only.** The ESP32 cannot see 5 GHz networks. If your network is missing from the list, your router may broadcast only 5 GHz under that name, or merge both bands in a way that hides 2.4 GHz. Turn 2.4 GHz on in the router app, or pick a 2.4 GHz network. Networks with a sign-in web page, like hotels and cafes, do not work.

Give it a minute after a fresh flash. The first join attempt after boot can time out and report a wrong password even when the password is right. The board retries every 30 seconds and usually lands about a minute after power up.

Now drive it over the air.

```bash
export GROKFACE_HOST=grokface.local
./grokface oooh
./grokface check --host grokface.local
```

Add the `export` line to `~/.zshrc` to keep it. You can also open `http://grokface.local` in a browser on the same Wi-Fi for a button per face.

### More than one Grokky, or a token

```bash
./grokface wifi setup --name office         # answers at office.local
./grokface wifi setup --token <make-one-up> # nobody without the token can change the face
```

With a token set, commands need `--token` or `GROKFACE_TOKEN`, and the relay needs `GROKFACE_TOKEN` in its env file. Changing the Wi-Fi network always needs the USB cable, so nobody can do it over the network.

### Reserve the address

`grokface.local` works on Macs, iPhones and Raspberry Pi OS. If the name ever stops resolving, the number address still works. Reserve it for `grokface` in your router (often called a DHCP reservation) so it never moves.

## Buzzer volume

Firmware 0.3.4 starts the buzzer at volume 100, the loudest setting. Earlier builds started at 60, which was too quiet to hear. Turn it down if Grokky gets chatty.

```bash
./grokface buzz volume 70
```

The volume is saved on the board and survives flashing.

## Flashing by hand

If you already live in PlatformIO, run these in `firmware/`.

```bash
pio run -t upload
pio device monitor
```

Quit the monitor with Control+C before you use `./grokface`, or it reports that the port is busy.

The picture orientation is `LCD_ORIENTATION` in `firmware/include/board_pins.h`. The default 0x68 puts the USB port at the bottom, which is how the board sits in the case. Use 0xA8 for USB on top, handy on a bench with no case.

Next up, a home for the relay.
