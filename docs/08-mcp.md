# 8. MCP endpoint and connecting agents

[Back to the guide](README.md) · Previous, [the relay](07-relay.md) · Next, [how bots post status](09-bot-status.md)

This is the fun part. Once the MCP endpoint is up, any agent you trust can make Grokky raise its eyebrows.

## What the endpoint is

The relay runs a small MCP server that speaks streamable HTTP on `POST /mcp` and answers with plain JSON. It turns on when `GROKKY_MCP_TOKEN` is set, and every request must send `Authorization: Bearer <token>`. It listens on `127.0.0.1:8788` on the hub, and `tailscale serve` publishes it to your tailnet.

```mermaid
sequenceDiagram
    autonumber
    participant Agent as Your agent
    participant TS as tailscale serve (HTTPS)
    participant Relay as grokky_relay.py
    participant G as Grokky
    Agent->>TS: POST /mcp, Authorization Bearer token
    TS->>Relay: http://127.0.0.1:8788/mcp
    Relay->>Relay: check token, classify, update the table
    Relay->>G: POST /cmd {"state", "text", "buzz"}
    G-->>Relay: {"ok":true}
    Relay-->>Agent: result, with what is on screen
```

## The tools

| Tool | What it does |
| --- | --- |
| `post_status` | Report a status line with your bot name. Grokky picks the face and buzz from the words. The one most bots want. |
| `set_face` | Show a specific face with optional text, progress, motion and buzz. Pass `source` with your bot name so you get your own row. |
| `buzz` | Play a pattern, within quiet hours and the buzz limits |
| `get_state` | What is on screen, firmware version, the last status, whether a buzz can play now, and the whole status board table |

## The token

| Name | Where it lives |
| --- | --- |
| `GROKKY_MCP_TOKEN` | in `~/.config/grokface/relay.env` on the hub, `chmod 600` |

Make it long and random, for example with `openssl rand -hex 24`. Paste it straight into the env file and into your agent's connector settings. Never put it in git, a screenshot, a chat or a shell history you share. To rotate it, change the env file, restart the relay and update each agent.

## Smoke test from the hub

Load the token into your shell without printing it, then ask for the tool list.

```bash
set -a; . ~/.config/grokface/relay.env; set +a
curl -s http://127.0.0.1:8788/mcp \
  -H "Authorization: Bearer $GROKKY_MCP_TOKEN" \
  -H 'Content-Type: application/json' \
  -d '{"jsonrpc":"2.0","id":1,"method":"tools/list"}' | python3 -m json.tool | head -20
```

Then make Grokky say hi.

```bash
curl -s http://127.0.0.1:8788/mcp \
  -H "Authorization: Bearer $GROKKY_MCP_TOKEN" \
  -H 'Content-Type: application/json' \
  -d '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"post_status","arguments":{"source":"Scout","text":"Roundup posted"}}}'
```

Grokky shows `Scout` and `Roundup posted` with the done face and a chirp. A request without the token gets `401 unauthorized`.

## Connect Grok Bot

Add Grokky as a custom MCP connector.

| Field | Value |
| --- | --- |
| URL | `https://<hub-name>.<your-tailnet>/mcp` |
| Auth | header `Authorization` with `Bearer ` and your token |

Grok Bot has to reach your tailnet for this to work, so connect Tailscale in Grok Bot first. Then ask your bot to call `get_state`. If it comes back with the face on screen, you are in business.

## Connect any other agent through mcp-remote

Clients that only speak local stdio servers, or that do not send custom headers, can use [mcp-remote](https://github.com/geelen/mcp-remote) as a bridge. It runs with `npx`, so the computer needs Node.js and must be on your tailnet.

```json
{
  "mcpServers": {
    "grokky": {
      "command": "npx",
      "args": [
        "-y",
        "mcp-remote",
        "https://<hub-name>.<your-tailnet>/mcp",
        "--transport",
        "http-only",
        "--header",
        "Authorization:${GROKKY_AUTH_HEADER}"
      ],
      "env": {
        "GROKKY_AUTH_HEADER": "Bearer <your GROKKY_MCP_TOKEN>"
      }
    }
  }
}
```

- `Authorization:${GROKKY_AUTH_HEADER}` has no spaces around the colon on purpose. Some clients mangle spaces inside `args`, and spaces inside `env` are fine.
- `--transport http-only` skips the SSE fallback, which the relay does not offer.
- For a config file you sync or share, use `--header-file` with a file that holds `Authorization: Bearer <token>` and lives only on that machine.

Same idea in Cursor, Claude Desktop, Windsurf and friends. They all read this `mcpServers` shape.

## Agents on the hub itself

A script on the Pi can skip Tailscale and talk to `http://127.0.0.1:8788/mcp` with the same bearer header, exactly like the smoke test above.

Next, how to make your bots say useful things.
