# The Grokky build guide

<p align="center">
  <img src="status/status_ladder.gif" width="420" alt="Grokky cycles through needs you, error, working, done and the quiet summary">
</p>

Welcome to the long version. Follow the steps in order and you end up with a tiny Macintosh on your desk that tells you what every one of your bots is up to. Skip around if you already have parts of it running.

| Step | Guide | Time |
| --- | --- | --- |
| 1 | [Parts list](01-parts.md) | a few clicks and a wait for the mail |
| 2 | [Print and assemble the case](02-print-the-case.md) | an evening of printing, 15 minutes of screws |
| 3 | [Wiring and the buzzer](03-wiring-and-buzzer.md) | 2 minutes, no soldering |
| 4 | [Firmware, flashing and Wi-Fi](04-firmware.md) | 15 minutes |
| 5 | [The Pi Zero 2 W hub](05-pi-hub.md) | 20 minutes |
| 6 | [Tailscale and tailscale serve](06-tailscale.md) | 10 minutes |
| 7 | [The relay and its status board](07-relay.md) | 15 minutes |
| 8 | [MCP endpoint and connecting agents](08-mcp.md) | 10 minutes |
| 9 | [How bots post status](09-bot-status.md) | a coffee |
| 10 | [Troubleshooting and FAQ](10-troubleshooting.md) | hopefully never |

Reference pages

- [Host CLI, faces, motions and the board protocol](reference.md)
- [Face and motion gallery](gallery.md)
- [Firmware notes](firmware-notes.md), the deep end for people who like reading register dumps

## The big picture

```mermaid
flowchart LR
    subgraph bots["Your bots and agents"]
        A["Grok Bot agent"]
        B["Any MCP client<br/>through mcp-remote"]
        C["Bots that post to a<br/>Deskboard status tile<br/>(optional)"]
    end
    subgraph hub["Pi Zero 2 W hub"]
        TS["tailscale serve<br/>HTTPS on your tailnet"]
        R["grokky_relay.py<br/>status board + MCP server<br/>127.0.0.1:8788"]
    end
    G["Grokky McGrokface<br/>ESP32-S3 in a tiny Mac"]
    A -- "MCP over HTTPS<br/>bearer token" --> TS
    B -- "MCP over HTTPS<br/>bearer token" --> TS
    TS --> R
    C -. "poll every 15 s" .-> R
    R -- "POST /cmd over<br/>2.4 GHz Wi-Fi" --> G
```

The board never joins your tailnet. It sits on home Wi-Fi next to the hub, and the hub is the only thing that talks to it. Your agents reach the hub through Tailscale with a bearer token, and nobody else can.

## What I need from you before you start

- A 3D printer, or a friend with one
- A Mac for flashing. Linux should behave the same, but every step here was tested on a Mac.
- A Raspberry Pi Zero 2 W if you want the always-on hub. Any always-on Linux box works too.
- A free Tailscale account if you want agents outside your house to reach Grokky
