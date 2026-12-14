<p align="center">
  <img src="docs/welcome.gif" width="560" alt="Grokky McGrokface whooshes in, raises its eyebrows and says HI! I'm Grokky McGrokface">
</p>

<h1 align="center">Grokky McGrokface</h1>

<p align="center">A desk face for your AI agents, living in a tiny 3D-printed Macintosh.<br>
It looks busy while your bots work, worried when one needs you, and smug when a job ships. A Pi relay can bring their updates to the display.</p>

<p align="center">
  <a href="docs/README.md"><b>Build guide</b></a> ·
  <a href="docs/01-parts.md">Parts</a> ·
  <a href="docs/04-firmware.md">Flash it</a> ·
  <a href="docs/07-relay.md">Status board</a> ·
  <a href="docs/08-mcp.md">Connect agents</a> ·
  <a href="docs/10-troubleshooting.md">Help</a>
</p>

## Why

Frank Zappa was wisely quoted saying "The computer can't tell you the emotional story. It can give you the exact mathematical design, but what's missing is the eyebrows". To solve for this, I've created Grokky McGrokface.

I run a small crew of bots. They post when they start a job, finish one, break something or need me. Grokky keeps the latest word from every one of them, shows the most urgent, takes turns when there is a tie, and buzzes only when something gets more urgent. Tap the case and it says "Got it".

<p align="center">
  <img src="docs/status/status_needs_you.gif" width="200" alt="Scout needs a look">
  <img src="docs/status/status_working.gif" width="200" alt="Scribe drafting the post">
  <img src="docs/status/status_done.gif" width="200" alt="Scout roundup posted">
</p>

## How it fits together

```mermaid
flowchart LR
    A["Your agents"] -- "MCP + bearer token<br/>over Tailscale" --> R["Relay on a<br/>Pi Zero 2 W"]
    R -- "2.4 GHz Wi-Fi" --> G["Grokky"]
```

- **Grokky** is a Waveshare ESP32-S3-LCD-1.69 with a 280 x 240 screen, a buzzer and a motion sensor, in a remix of whosdadog's Working Macintosh Mini.
- **The relay** is one Python file on a Pi Zero 2 W. It runs the status board and an MCP server.
- **Your agents** talk to the relay over MCP. Grok Bot connects directly, anything else through mcp-remote.

## Requirements

- Waveshare ESP32-S3-LCD-1.69 without touch and a short-boot USB-C data cable. Get the board from [Amazon](https://link.amazon/B06v1Vqt2) (affiliate link) or [Waveshare](https://www.waveshare.com/esp32-s3-lcd-1.69.htm).
- A Mac with Git and Homebrew for the quick setup below. Homebrew installs Node.js and PlatformIO.
- A 3D printer, filament, a few M2 screws, one heat set insert and a UGREEN 90 degree USB-C adapter (3 pack) for the case. [Amazon](https://link.amazon/B0dacsdOi) (affiliate link)
- 2.4 GHz Wi-Fi to use the board over the network.
- An optional Raspberry Pi Zero 2 W with Python 3.9 or newer for the relay. Use Tailscale to reach it from outside your home network.

The Amazon links for the display board and the USB-C adapter above are affiliate links. As an Amazon Associate I earn from qualifying purchases, at no extra cost to you.

See the [full parts list and sizes](docs/01-parts.md).

## Setup

Try the board over USB on a Mac in about five minutes. The first flash may take longer while PlatformIO downloads its tools.

1. Clone the repo and open its folder in Terminal.

   ```bash
   git clone https://github.com/discoposse/GrokkyMcGrokface.git GrokkyMcGrokFace && cd GrokkyMcGrokFace
   ```

2. Install the tools and the host CLI dependencies.

   ```bash
   brew install node platformio && (cd host && npm install)
   ```

3. Plug in the board with the USB-C data cable. Flash it and try a face.

   ```bash
   (cd host && ./grokface flash && ./grokface excited "Hi!")
   ```

4. Follow the [build guide](docs/README.md) for the case, Wi-Fi, Pi hub, status board and agent setup.

## Configuration

- To set up Wi-Fi, keep the USB cable plugged in and run `(cd host && ./grokface wifi setup)` from the repo root. The CLI prompts for your network and password. See the [firmware guide](docs/04-firmware.md#put-it-on-wi-fi).
- For the relay service, start with `host/relay/relay.env.example` for addresses and tokens and `host/relay/relay.example.json` for settings such as quiet hours. Follow the [relay guide](docs/07-relay.md#install) to set them up on the hub.

## Tests

Run these from the repo root. The firmware tests need `g++` or `clang++` with C++17 support. The host tests need the Node.js packages from setup and Python 3.9 or newer. They use a mock board and include the relay tests.

```bash
firmware/test/run.sh
host/test/run.sh
```

To run only the relay tests, use `python3 host/relay/test_relay.py`.

## Repo layout

| Folder | What lives there |
| --- | --- |
| `docs/` | the build guide, reference, gallery and firmware notes |
| `firmware/` | PlatformIO project for the board |
| `host/` | the `grokface` CLI, and `host/relay/` for the relay and MCP server |
| `case/` | print files, renders and build scripts |
| `tools/sim/` | desktop renderer that draws every GIF in this repo from the firmware's own drawing code |
| `tools/welcome/` | the script behind the welcome GIF |

## Licenses

- Firmware, host, scripts and docs are MIT, see `LICENSE`.
- Everything in `case/stl` and `case/previews` is CC BY-NC-SA 4.0, see `case/LICENSE`. It is a remix of "Working Macintosh Mini" by whosdadog (https://www.thingiverse.com/thing:7404989). Non-commercial use only, credit required, and changes must be shared under the same license.
