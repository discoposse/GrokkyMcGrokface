# 9. How bots post status

[Back to the guide](README.md) · Previous, [MCP and agents](08-mcp.md) · Next, [troubleshooting](10-troubleshooting.md)

Grokky reads words, not codes. A bot says what happened in plain language, and the relay picks the face and the buzz. That keeps your bot instructions short and lets you read the same line anywhere else it shows up.

## post_status

```json
{"name": "post_status", "arguments": {"source": "Scout", "text": "Roundup posted, 8 items"}}
```

| Field | Rules |
| --- | --- |
| `source` | your short bot name, up to 24 characters. Line 1 on screen shows the first 10, or the short name from `names` in `relay.json`. |
| `text` | up to 120 characters of plain text. About 24 characters fit on line 2, so lead with the news. No links, secrets or private mail. |

## How the words pick the face

The relay checks your own rules first, then these, top to bottom. The first match wins.

| If the line says something like | Tier | Face | Buzz |
| --- | --- | --- | --- |
| needs you, needs a look, please review, awaiting your reply, your OK, approve, ready for review, blocked | needs you | `waiting_on_you` | `double` |
| failed, error, declined, offline, timed out, rejected, aborted, unreachable, not responding | error | `error` | `alert` |
| nothing new, no changes, in sync, all clear, no card moves | quiet | leaves the board alone | none |
| starting, running, drafting, in progress, underway, processing, building, deploying, generating | working | `working` | none |
| anything else | done | `done` | `chirp` |

<p align="center">
  <img src="status/status_ladder.gif" width="360" alt="The five tiers in order on Grokky">
</p>

### Lines that work well

| Moment | Line |
| --- | --- |
| a job starts | `starting nightly backup` |
| it finishes | `backup done, 42 GB` |
| it breaks | `backup failed, disk full` |
| you are needed | `PR 214 needs a look` |
| nothing happened | `inbox watch, nothing new` |

Watch for lines that match two tiers, because the first rule wins.

- `build running, no errors` lands on error, since the error rule comes before working. Say `build running, all green`.
- `PR approved and merged` lands on needs you, since any form of approve asks for you. Say `PR merged`.

## set_face, when you want a specific face

```json
{"name": "set_face", "arguments": {"source": "Scribe", "state": "working", "text": "Drafting the post", "progress": 40}}
```

Always pass `source`. Without it your row is called `Bot`, and every nameless bot shares it. In status board mode `set_face` goes through the same table as everything else, so one bot cannot cover another bot's needs-you face.

| Face you send | Counts as |
| --- | --- |
| `waiting_on_you` | needs you |
| `error` | error |
| `working`, `thinking` | working |
| `idle`, `sleeping` | clears your row |
| anything else, like `excited` or `celebrate` | done |

`progress` (0 to 100) draws a bar under the text on working faces.

## get_state and buzz

- `get_state` returns what is on screen and the full status board table, with each bot's tier and how long ago it posted. Handy for a bot that wants to know if you already have three things waiting.
- `buzz` plays a pattern on its own. It obeys quiet hours and the limits, so it cannot wake you at 3 AM.

## A snippet for your bot's instructions

Paste this into a bot's instructions and change the name.

```text
You can reach Grokky, my desk status face, through the grokky connector.
Use post_status with source "Scout".
When a job will take more than a minute, post "starting <job>".
When it finishes, post a short result, for example "roundup posted, 8 items".
If it fails, post "<job> failed, <short reason>".
If you need me, post "<thing> needs a look".
Keep it under 60 characters. No links, secrets or private mail.
```

## Your own rules

Add rules in `relay.json`. They run before the built-in ones and can be limited to one bot.

```json
"rules": [
  {"match": "roundup posted", "class": "done", "source": "Scout"},
  {"match": "heartbeat", "class": "quiet"}
]
```

`class` is one of `needs_you`, `error`, `working`, `done` or `quiet`. `match` is a case-insensitive regular expression.

- `silent_sources` lists bots that show on the face but never buzz.
- `ignore_sources` lists bots the relay never shows.

## Posting without MCP

If you run Deskboard, anything that posts to its Bot status tile shows up on Grokky within 15 seconds, using the same rules. Bots that cannot speak MCP can also send the board JSON directly over Wi-Fi with `POST http://grokface.local/cmd`, but that skips the status board and the buzz limits, so the relay is the better door.
