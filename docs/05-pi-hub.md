# 5. The Pi Zero 2 W hub

[Back to the guide](README.md) · Previous, [firmware](04-firmware.md) · Next, [Tailscale](06-tailscale.md)

Grokky is happiest with a small always-on buddy. A Pi Zero 2 W next to it runs the relay, keeps the status board ticking and gives your agents one tidy address to talk to. Any always-on Linux machine works the same way, so swap in whatever you have.

Throughout this guide `<hub-name>` stands for whatever you name the Pi. Pick something you like. Silly names encouraged.

## Image the card

1. Install [Raspberry Pi Imager](https://www.raspberrypi.com/software/) on your computer.
2. Choose **Raspberry Pi Zero 2 W**, then **Raspberry Pi OS Lite (64-bit)**. No desktop needed.
3. Open the settings (the gear, or **Edit settings**) and set
    - hostname `<hub-name>`
    - a username and password of your choice
    - your Wi-Fi network and country. The Pi Zero 2 W is 2.4 GHz only too, same as Grokky.
    - SSH on, with your public key if you have one
4. Write the card, put it in the Pi and power it up. Give it a couple of minutes on the first boot.

## Log in

```bash
ssh <you>@<hub-name>.local
```

If `.local` does not resolve, find the Pi's address in your router's device list.

## Get it ready

Raspberry Pi OS Lite ships with Python 3, which is all the relay needs. Add git and pull the repo into your home folder.

```bash
sudo apt update && sudo apt full-upgrade -y
sudo apt install -y git
cd ~
git clone https://github.com/discoposse/GrokkyMcGrokface.git GrokkyMcGrokFace
python3 --version                  # 3.9 or newer
```

The systemd unit expects the repo at `~/GrokkyMcGrokFace`. Put it somewhere else and you edit one line in the unit later.

## Check that the Pi can see Grokky

Grokky and the Pi need to be on the same Wi-Fi.

```bash
curl -s http://grokface.local/status
```

You should get a line of JSON with `"ok":true` and the face that is showing. If the name does not resolve, use the address from the board's screen or from `./grokface wifi status` on your Mac, and use that address everywhere this guide says `grokface.local`.

> [!TIP]
> Guest networks and some mesh systems keep devices apart. If the Pi cannot reach Grokky but your Mac can, look for client isolation or AP isolation in the router settings and turn it off, or move both to your main network.

## Run the relay tests

The relay is one Python file with no extra packages. The test suite runs without any hardware, so this is a quick sanity check.

```bash
cd ~/GrokkyMcGrokFace/host/relay
python3 test_relay.py
```

All green? Onward.

> [!NOTE]
> A photo of a real hub goes here once I take one.
