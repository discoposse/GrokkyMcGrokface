# 7. The relay and its status board

[Back to the guide](README.md) · Previous, [Tailscale](06-tailscale.md) · Next, [MCP and agents](08-mcp.md)

The relay is the brain on the hub. It keeps the latest status of every bot, picks the most urgent one, shows it on Grokky, buzzes when it should and stays quiet when it should not. It is one Python file, [`host/relay/grokky_relay.py`](../host/relay/grokky_relay.py), standard library only, Python 3.9 or newer. This page covers relay 0.2.1.

## How a status becomes a face

```mermaid
flowchart TD
    P["A bot reports a status<br/>MCP post_status or set_face,<br/>or a line on the Deskboard tile"] --> W{"What do the words say?"}
    W -- "needs you, needs a look,<br/>please review, blocked" --> N["needs you"]
    W -- "failed, error, timed out,<br/>unreachable" --> E["error"]
    W -- "starting, running,<br/>building, deploying" --> K["working"]
    W -- "nothing new, no changes,<br/>in sync" --> Q["quiet<br/>(never clears needs you or error)"]
    W -- "anything else" --> D["done"]
    N & E & K & D & Q --> T["Table, one row per bot"]
    T --> TOP{"Highest tier on the table"}
    TOP --> S["Show that tier.<br/>Several bots in it take turns every 9 s"]
    S --> B{"Did this bot just move<br/>up into the top tier?"}
    B -- yes --> Z["Buzz, unless quiet hours<br/>or the buzz limit says no"]
    B -- no --> Silent["No buzz"]
```

## The tiers

| Tier | Face | Buzz | Stays until |
| --- | --- | --- | --- |
| needs you | <img src="status/status_needs_you.gif" width="150" alt="needs you face"> `waiting_on_you` | `double` | you tap the case, or the same bot posts something new |
| error | <img src="status/status_error.gif" width="150" alt="error face"> `error` | `alert` | a tap, or 60 minutes |
| working | <img src="status/status_working.gif" width="150" alt="working face with progress bar"> `working`, with a progress bar if one was sent | none | 10 minutes with no update |
| done | <img src="status/status_done.gif" width="150" alt="done face"> `done` | `chirp` | 5 minutes |
| nothing active | <img src="status/status_idle.gif" width="150" alt="idle face with quiet summary"> `idle` with a summary like `3 bots quiet` and `last Scout 9:26 AM` | none | something happens. After 20 minutes the face dozes off. |

Line 1 on screen is always the bot name, cut to 10 characters. Line 2 is what it said.

```mermaid
stateDiagram-v2
    direction LR
    [*] --> Idle
    Idle --> Done: a bot finishes
    Idle --> Working: a bot starts
    Working --> Done: it finishes
    Working --> Idle: 10 min, no update
    Done --> Idle: 5 min
    Idle --> Error: something fails
    Working --> Error: something fails
    Error --> Idle: tap, or 60 min
    Idle --> NeedsYou: a bot needs you
    Working --> NeedsYou: a bot needs you
    Error --> NeedsYou: a bot needs you
    NeedsYou --> GotIt: tap the case
    GotIt --> Idle: 4 s later, next tier shows
```

The diagram follows one bot. With several bots, the screen shows whichever row sits highest.

## Rotation

Two bots in the same tier take turns every 9 seconds. Nobody hogs the screen, and nothing gets lost under a newer post.

<p align="center">
  <img src="status/status_rotation.gif" width="320" alt="Two done bots taking turns on screen">
  <br><sub>Sped up here. On the desk each bot gets 9 seconds.</sub>
</p>

## Tap to ack

When Grokky is asking for you, tap the case. It says "Got it", clears that bot's needs-you or error row, and moves on to the next most urgent thing.

<p align="center">
  <img src="status/status_tap_ack.gif" width="320" alt="A needs you face, then Got it after a tap, then the working face of the next bot">
</p>

A tap on the idle face brings the quiet summary back. A double tap still plays the celebrate face, then the board repaints.

## Buzz rules

- A bot buzzes only when it moves **up** into the tier that is on screen. A second done from the same bot stays silent.
- Quiet hours, 22:00 to 08:00 by default, never buzz. Faces still change so you see them in the morning.
- At least 60 seconds between buzzes and at most 10 an hour.
- No reminder buzzes in status board mode. Grokky asks once and waits patiently.

## Night mode

During quiet hours the relay dims the backlight to 35 with the board's `brightness` command, and brings it back to 255 in the morning. Set `dim_at_night` to false if you like a glowing Mac at 2 AM.

## Install

On the hub, as your normal user. No sudo needed.

```bash
mkdir -p ~/.config/systemd/user ~/.config/grokface
cd ~/GrokkyMcGrokFace/host/relay
cp relay.env.example ~/.config/grokface/relay.env
chmod 600 ~/.config/grokface/relay.env
cp relay.example.json ~/.config/grokface/relay.json
```

### relay.env

This file holds addresses and secrets. It never goes in git. Open it with `nano ~/.config/grokface/relay.env` and set these.

| Variable | What to put there |
| --- | --- |
| `GROKFACE_HOST` | `grokface.local`, or the board's number address |
| `GROKFACE_TOKEN` | only if you set a token in `wifi setup` |
| `GROKKY_DESKBOARD_URL` | the base URL of your Deskboard if you run one, or `off` for MCP only |
| `GROKKY_MCP_TOKEN` | a long random string. Setting it turns the MCP server on. Make one with `openssl rand -hex 24` and paste it in. |
| `GROKKY_MCP_BIND` | `127.0.0.1`. tailscale serve does the outside work. |
| `GROKKY_MCP_PORT` | `8788` |

> [!NOTE]
> Deskboard is my desk dashboard. Its Bot status tile is where my bots were posting before Grokky existed, so the relay can poll it. You do not need it. With `GROKKY_DESKBOARD_URL=off` the relay skips polling, and `post_status` goes straight to the face.

### relay.json

This file holds behavior. Start from the example and flip the status board on.

```json
{
  "timezone": "America/Chicago",
  "quiet_hours": "22:00-08:00",
  "min_buzz_gap_seconds": 60,
  "max_buzzes_per_hour": 10,
  "silent_sources": [],
  "ignore_sources": [],
  "status_board": {
    "enabled": true,
    "rotate_seconds": 9,
    "done_minutes": 5,
    "working_minutes": 10,
    "error_max_minutes": 60,
    "name_max": 10,
    "names": {"Research Assistant": "Research"},
    "dim_at_night": true,
    "day_brightness": 255,
    "night_brightness": 35
  }
}
```

| Setting | What it does |
| --- | --- |
| `timezone` | your time zone, for quiet hours and the idle summary stamp |
| `quiet_hours` | no buzzing in this window. An empty string turns it off. |
| `silent_sources` | bots that show on the face but never buzz |
| `ignore_sources` | bots the relay never shows |
| `rules` | your own word rules, checked first. See [step 9](09-bot-status.md#your-own-rules). |
| `status_board.enabled` | the status board. Off means the older one-line-at-a-time mode. |
| `rotate_seconds` | how long each bot gets when several share a tier |
| `done_minutes`, `working_minutes`, `error_max_minutes` | how long each tier hangs around |
| `needs_you_max_minutes` | 0, the default, means until tapped |
| `names` | short names for long bot names |
| `dim_at_night`, `day_brightness`, `night_brightness` | night mode |

Check what the relay sees. Tokens print as `(set)`, never as values.

```bash
python3 grokky_relay.py --print-config
```

### Try a line before you commit

```bash
python3 grokky_relay.py --test-line "Scout|PR needs a look" --dry-run
python3 grokky_relay.py --test-line "Scout|PR needs a look"
```

The first prints what it would send. The second puts it on Grokky.

## Run it as a service

```bash
cp ~/GrokkyMcGrokFace/host/relay/grokky-relay.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now grokky-relay
sudo loginctl enable-linger "$USER"     # keeps it running with nobody logged in
```

If the repo lives somewhere other than `~/GrokkyMcGrokFace`, edit the `ExecStart` line in the unit first.

Check on it.

```bash
systemctl --user status grokky-relay
journalctl _UID=$(id -u) -t python3 -n 30 --no-pager
```

On Raspberry Pi OS `journalctl --user` often shows nothing, because user journals are not kept separately. The `_UID` form above always works.

A healthy start looks like this.

```text
mcp   listening on 127.0.0.1:8788 /mcp
grokky relay 0.2.1, tile botstatus every 15s, quiet hours 22:00-08:00, status board on
light brightness 255
```

With Deskboard off, you see `start no deskboard_url, MCP only` instead of the tile line count.

Now go back and run the `tailscale serve` command from [step 6](06-tailscale.md#publish-the-mcp-port) if you have not yet.

## Updating and rolling back

```bash
cd ~/GrokkyMcGrokFace && git pull
cp ~/.config/grokface/relay.json ~/.config/grokface/relay.json.bak-$(date +%Y%m%d-%H%M)
systemctl --user restart grokky-relay
```

Back up `relay.json` before you change it. To turn the status board off, set `status_board.enabled` to false and restart the service.

> [!NOTE]
> The relay starts with an empty table after every restart. Lines already on the Deskboard tile count as old news, so the idle summary appears after the first new post.
