# Grokky relay and MCP server

Grokky shows what your Grok Bots are doing. Bots already post a short line to the Deskboard Bot status tile when a job finishes, fails or needs you. The relay reads that tile and turns each new line into a face and, when it makes sense, a buzz.

The same process can also run an MCP server, so a Grok Bot agent can set a face, post a status, play a buzz or read the face directly. Both paths share one connection to the board, one set of rules, and one set of buzz limits and quiet hours.

```
 bots ──post_status──> Deskboard Bot status tile ──poll──┐
                                                         ├─> relay ──Wi-Fi POST /cmd──> Grokky
 Grok Bot agents ──MCP (streamable HTTP, bearer token)───┘
```

`grokky_relay.py` is one Python file that needs only the standard library (Python 3.9 or newer).

## Where it runs

Run it on the always-on machine that hosts Deskboard. That machine reads the tile on 127.0.0.1 and sits on the same home network as the board, so it reaches `grokface.local` over Wi-Fi. The board itself never needs to be on the tailnet.

If the board is plugged into a computer by USB instead, run `./grokface serve` there and set `"serve_port": 8787` in the relay config.

## What each line does

| Line looks like | Face | Buzz |
| --- | --- | --- |
| needs you, your OK, approve, ready for review, blocked | `waiting_on_you` | `double` |
| failed, error, declined, offline, timed out | `error` | `alert` |
| starting, running, drafting, in progress | `working` | none |
| nothing new, no changes, in sync, no card moves | face left alone so it can sleep | none |
| anything else (bots post when a job finishes) | `done` | `chirp` |

The face shows the bot name on the first line and its status on the second. When several lines arrive in one poll, the most urgent one shows and buzzes once.

Add your own rules in the config file. They are checked before the built-in ones, and each can be limited to one bot.

```json
"rules": [{"match": "roundup posted", "class": "done", "source": "Hyperion"}]
```

`ignore_sources` hides a bot completely. `silent_sources` shows its lines without buzzing.

## Buzz limits

- Quiet hours (default 22:00 to 08:00 in America/New_York) never buzz. The face still changes, so you see it in the morning.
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

## Try it

```bash
cd host/relay
python3 test_relay.py                                    # tests, no hardware
python3 grokky_relay.py --print-config                   # settings, tokens hidden
python3 grokky_relay.py --test-line "Christie|Need your OK on the reply" --dry-run
GROKFACE_HOST=grokface.local python3 grokky_relay.py --test-line "Christie|Need your OK on the reply"
python3 grokky_relay.py --once --dry-run                 # read the tile once, show what it would send
python3 grokky_relay.py                                  # run for real, Control+C stops it
```

## Install as a service

`grokky-relay.service` is a systemd user service with the steps at the top of the file. Settings go in `~/.config/grokface/relay.env` (start from `relay.env.example`) and optionally `~/.config/grokface/relay.json` (start from `relay.example.json`). Neither file belongs in git.
