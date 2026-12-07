# Grokky relay and MCP server

The step by step setup, with pictures, is in the build guide. Start at [the relay](../../docs/07-relay.md), then [MCP and agents](../../docs/08-mcp.md) and [how bots post status](../../docs/09-bot-status.md). This page is the short technical reference.

Grokky shows what your Grok Bots are doing. Bots already post a short line to the Deskboard Bot status tile when a job finishes, fails or needs you. The relay reads that tile and turns each new line into a face and, when it makes sense, a buzz.

The same process can also run an MCP server, so a Grok Bot agent can set a face, post a status, play a buzz or read the face directly. Both paths share one connection to the board, one set of rules, and one set of buzz limits and quiet hours.

```
 bots ──post_status──> Deskboard Bot status tile ──poll──┐
                                                         ├─> relay ──Wi-Fi POST /cmd──> Grokky
 Grok Bot agents ──MCP (streamable HTTP, bearer token)───┘
```

`grokky_relay.py` is one Python file that needs only the standard library (Python 3.9 or newer).

## Where it runs

Run it on an always-on machine on the same home network as the board, so it reaches `grokface.local` over Wi-Fi. A Pi Zero 2 W is a good fit, see below. The board itself never needs to be on the tailnet.

If the board is plugged into a computer by USB instead, run `./grokface serve` there and set `"serve_port": 8787` in the relay config.

## What each line does

| Line looks like | Face | Buzz |
| --- | --- | --- |
| needs you, needs a look, please review, awaiting your reply, your OK, approve, ready for review, blocked | `waiting_on_you` | `double` |
| failed, error, declined, offline, timed out, rejected, aborted, unreachable | `error` | `alert` |
| starting, running, drafting, in progress, underway, processing, building, deploying | `working` | none |
| nothing new, no changes, in sync, no card moves | face left alone so it can sleep | none |
| anything else (bots post when a job finishes) | `done` | `chirp` |

The face shows the bot name on the first line and its status on the second. When several lines arrive in one poll, the most urgent one shows and buzzes once.

Add your own rules in the config file. They are checked before the built-in ones, and each can be limited to one bot.

```json
"rules": [{"match": "roundup posted", "class": "done", "source": "Scout"}]
```

`ignore_sources` hides a bot completely. `silent_sources` shows its lines without buzzing.

## Status board mode

With `"status_board": {"enabled": true}` in `relay.json`, the relay keeps the latest status of every bot and the face becomes a live board for all of them, instead of showing one line at a time.

| Status | Face | Buzz | On screen until |
| --- | --- | --- | --- |
| needs you | `waiting_on_you` | `double` | a tap on the case, or the same bot posts something new |
| error | `error` | `alert` | a tap, or 60 minutes |
| working | `working`, with a progress bar if one was sent | none | 10 minutes with no update |
| done | `done` | `chirp` | 5 minutes |
| nothing active | `idle` with a summary such as `3 bots quiet` / `last Scout 9:26 AM` | none | the face falls asleep after 20 minutes |

- The most urgent status wins. Needs you first, then error, then working, then done. Bots in the same tier take turns every 9 seconds.
- Line 1 is the bot name, cut to 10 characters. `names` maps a long name to a short one, for example `{"Research Assistant": "Research"}`.
- A bot buzzes only when it moves up a tier that is on screen, and quiet hours and the buzz limits still apply. A second done from the same bot does not chirp again.
- A tap on a needs-you or error face shows "Got it" and clears it. A tap on the idle face brings the summary back.
- A "nothing new" line from a bot never clears its own needs-you or error face.
- During quiet hours the relay turns the backlight down with the board's `brightness` command and turns it back up in the morning.
- Every new line on the Deskboard tile lands in the table, not only the newest. MCP `set_face` goes through the same table, so one bot cannot cover another bot's needs-you face. Pass `source` with your short bot name. Without it the name is `Bot`. `idle` or `sleeping` from a bot clears that bot.
- `get_state` adds `status_board`, the table as the relay sees it.
- `show_quiet`, `default_face_ttl` and `remind_minutes` do nothing in this mode.

Turn it off by setting `enabled` to false and restarting the service.

## Buzz limits

- Quiet hours (default 22:00 to 08:00 in the `timezone` from relay.json) never buzz. The face still changes, so you see it in the morning.
- At least 60 seconds between buzzes, and at most 10 an hour. A line that misses its buzz still shows its face.
- Tap the case while a needs-you face is showing and the relay answers "Got it" and stops any reminders. Reminders are off unless you set `remind_minutes`.
- When the relay starts it treats the lines already on the tile as old, so a restart does not replay them.

## MCP server

The MCP server speaks streamable HTTP on `POST /mcp` and answers with plain JSON. It turns on when `GROKKY_MCP_TOKEN` is set, and every request must send `Authorization: Bearer <token>`.

| Tool | What it does |
| --- | --- |
| `set_face` | Show a face with optional text, progress, motion and buzz |
| `post_status` | Report a status line. By default it is posted to the Deskboard tile and the relay shows it on the next poll, so the tile and Grokky always agree. Without Deskboard it goes straight to the face. |
| `buzz` | Play a pattern, within quiet hours and the limits |
| `get_state` | The face on screen, firmware version, the last status shown, and whether a buzz can play now |

It listens on 127.0.0.1 by default. To let Grok Bot agents reach it, set `GROKKY_MCP_BIND` to the host's tailnet address and add the server to the bot as a custom MCP connector with the URL `http://<tailnet address>:8788/mcp` and the bearer token. Keep that address and the token out of this repo and out of chat.

## Run it on a Raspberry Pi

A Pi Zero 2 W next to the board makes a small kit that works on any Wi-Fi. The relay is standard library only, so the Pi needs no extra Python packages. The full walkthrough is in [the Pi hub guide](../../docs/05-pi-hub.md) and [the Tailscale guide](../../docs/06-tailscale.md). In short

1. Install Tailscale on the Pi and join it to your tailnet with `sudo tailscale up --hostname=<hub-name>`. Open the login link it prints.
2. Put the repo at `~/GrokkyMcGrokFace`, then follow the service steps below. Settings go in `~/.config/grokface/relay.env`.
3. If you use Deskboard on another machine, point `GROKKY_DESKBOARD_URL` at it and keep that address in `relay.env`, never in git. Without Deskboard, set `GROKKY_DESKBOARD_URL=off` for MCP only.
4. Stop the relay on any old host before you start the one on the Pi, so the board never has two relays.
5. For MCP, keep `GROKKY_MCP_BIND=127.0.0.1` and publish the port with `sudo tailscale serve --bg --https=443 http://127.0.0.1:8788`. Bots then use `https://<hub-name>.<your-tailnet>/mcp` with the bearer token. Run that command only after `GROKKY_MCP_TOKEN` is set.

## MCP only, no Deskboard

Set `GROKKY_DESKBOARD_URL=off` in `relay.env`, or `"deskboard_url": ""` in `relay.json`. The relay skips polling, `post_status` goes straight to the face and everything else works the same. Added in 0.2.1.

## Try it

```bash
cd host/relay
python3 test_relay.py                                    # tests, no hardware
python3 grokky_relay.py --print-config                   # settings, tokens hidden
python3 grokky_relay.py --test-line "Scout|Need your OK on the reply" --dry-run
GROKFACE_HOST=grokface.local python3 grokky_relay.py --test-line "Scout|Need your OK on the reply"
python3 grokky_relay.py --once --dry-run                 # read the tile once, show what it would send
python3 grokky_relay.py                                  # run for real, Control+C stops it
```

## Install as a service

`grokky-relay.service` is a systemd user service with the steps at the top of the file. Settings go in `~/.config/grokface/relay.env` (start from `relay.env.example`) and optionally `~/.config/grokface/relay.json` (start from `relay.example.json`). Neither file belongs in git.
