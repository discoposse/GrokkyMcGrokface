# 10. Troubleshooting and FAQ

[Back to the guide](README.md) · Previous, [how bots post status](09-bot-status.md)

Grokky is usually cheerful. When it is not, start here.

## Flashing and USB

| You see | Try this |
| --- | --- |
| `No board found` | Another USB-C cable, plugged straight into the Mac, then `./grokface list`. Plenty of cables only charge. |
| `is being used by ...` | Something holds the port. For a PlatformIO monitor answer `y`, or add `--force`. Otherwise quit that program. |
| `PlatformIO is not installed` | `brew install platformio`. The message shows the line too. |
| `could not talk to the board to copy the firmware` | Download mode. Hold BOOT, tap RST, let go of BOOT, flash again. In the case, hold BOOT while you replug the cable. |
| `did not answer yet` after a flash | Unplug, plug back in, `./grokface ping`. |
| `command not found` or `No such file` | Wrong folder. `cd ~/Documents/GrokkyMcGrokFace/host` first. |
| `serialport module missing` | `npm install` in the `host` folder |
| `timeout waiting for ack from device` | The board is not running the face firmware. `./grokface flash`. |
| `ping` shows the new face but the screen does not change | `./grokface brightness 255`, then unplug and replug |
| Still stuck | `GROKFACE_DEBUG=1 ./grokface ping` and share the output with whoever is helping |

## Wi-Fi

| You see | Try this |
| --- | --- |
| Your network is not in the list | 2.4 GHz only. Turn on 2.4 GHz in the router or pick a 2.4 GHz network. Sign-in web pages do not work. |
| A confused face that says `Wi-Fi password?` | The password was wrong, or this is the first try after a flash. Wait a minute. If it stays, run `./grokface wifi setup` again. Capital letters count. |
| `Can't find Wi-Fi` | Move closer to the router and check the 2.4 GHz point |
| A small Wi-Fi mark in the corner | A network is saved but not joined right now. It blinks while joining, shows a slash after a failed try and retries every 30 seconds. |
| `Could not find grokface.local` | Use the number address from the screen or `./grokface wifi status`. Same Wi-Fi as the board, no guest network, VPN off. |
| `did not answer` | Client isolation. Turn off AP or device isolation in the router, or move both devices to the main network. |
| `wants a token` | Add `--token` or set `GROKFACE_TOKEN`. Run `wifi setup` without `--token` to drop it. |
| Faces snap back to idle or text never shows | 0.3.0 had a timer bug. `./grokface flash`, then `./grokface check --host grokface.local`. |
| Start over | `./grokface wifi forget` with the cable in, then `./grokface wifi setup` |

## Buzzer

| You see | Try this |
| --- | --- |
| Commands succeed but there is no sound | Flash 0.3.4 or newer, which defaults to volume 100. Then `./grokface buzz test`. |
| Still quiet | `./grokface buzz volume 100`. A saved volume beats the default. |
| Too loud | `./grokface buzz volume 70`, or lower |
| No buzz from the relay | Quiet hours, the 60 second gap or the 10 an hour limit. The MCP reply says which in `buzz_skipped`. |

## Relay and status board

| You see | Try this |
| --- | --- |
| Nothing in the logs | `journalctl _UID=$(id -u) -t python3 -n 50 --no-pager`. `journalctl --user` often shows nothing on Raspberry Pi OS. |
| Service stops when you log out | `sudo loginctl enable-linger "$USER"` |
| `warn ... Name or service not known` right after boot | DNS was not ready yet. The relay retries with backoff and recovers by itself. |
| `warn Deskboard tile read failed` over and over | No Deskboard? Set `GROKKY_DESKBOARD_URL=off` and restart. |
| Idle face with no summary after a restart | Normal. The table starts empty and fills on the next post. |
| One bot's status hides another | Make sure every bot passes its own `source`. Nameless posts all share the `Bot` row. |
| A tap does nothing | Taps clear needs you and error faces only. Tap firmly on the case top. The motion thresholds live in `IMU_*` in `firmware/include/config.h`. |
| Screen too bright at night | Check `timezone` and `quiet_hours` in `relay.json`. Night mode follows quiet hours. |

## Tailscale and MCP

| You see | Try this |
| --- | --- |
| `tailscale serve` errors about HTTPS | Turn on MagicDNS and HTTPS Certificates in the admin console under DNS |
| `401 unauthorized` | Token mismatch. Check the `Authorization: Bearer` header against `GROKKY_MCP_TOKEN` on the hub, without pasting the token anywhere. |
| Connection refused through Tailscale | Is the relay running and listening on 127.0.0.1:8788? `tailscale serve status` should show the proxy. |
| `MCP is on but GROKKY_MCP_TOKEN is not set` | Put a token in `relay.env`. The relay refuses to open MCP without one, on purpose. |
| mcp-remote complains about SSE | Add `--transport http-only` |
| A cloud agent cannot connect | It has to be on your tailnet. The address only works inside it. |

## FAQ

**Does Grokky need the internet?**
No. It needs your Wi-Fi and something on that Wi-Fi to talk to it. The internet only comes in when your agents live elsewhere, and Tailscale handles that part.

**Does the board join my tailnet?**
No. The hub does. Grokky stays on your home Wi-Fi where only the hub talks to it.

**Can I skip the Pi?**
Yes. Run the relay on any always-on Mac or Linux machine on the same Wi-Fi. If Grokky is plugged into a computer by USB, run `./grokface serve` there and set `"serve_port": 8787` in `relay.json`.

**Can I run two Grokkys?**
Give each its own name with `./grokface wifi setup --name office`, and run one relay per board, each with its own `GROKFACE_HOST`.

**Why does a quiet line not clear a needs-you face?**
Because "nothing new" from a heartbeat job is not an answer to the question it asked you. Only a tap or a real post from the same bot clears it.

**Will it buzz at 3 AM?**
Not during quiet hours, ever. The face still changes, so you see it with your coffee.

**Why eyebrows?**
Frank Zappa said the computer can give you the exact mathematical design, but what is missing is the eyebrows. Grokky fixes that.

**Who are Scout, Scribe and Builder?**
Made-up bots for the renders. Name yours whatever you like, up to 10 characters on screen.
