# 6. Tailscale and tailscale serve

[Back to the guide](README.md) · Previous, [the Pi hub](05-pi-hub.md) · Next, [the relay](07-relay.md)

Your agents probably do not live in your house. Tailscale gives the hub a private HTTPS address that only devices on your tailnet can reach, with a real certificate and no ports opened on your router. Grokky itself never joins the tailnet. Only the hub does.

Placeholders on this page

| Placeholder | What it is |
| --- | --- |
| `<hub-name>` | the name you gave the Pi |
| `<your-tailnet>` | your tailnet's DNS name, shown in the Tailscale admin console under DNS. It looks like `tailXXXXXX.ts.net`. |

## Turn on MagicDNS and HTTPS

In the [Tailscale admin console](https://login.tailscale.com/admin/dns), open **DNS** and make sure **MagicDNS** is on and **HTTPS Certificates** is enabled. `tailscale serve` needs both for an HTTPS address.

## Install Tailscale on the Pi

```bash
curl -fsSL https://tailscale.com/install.sh | sh
sudo tailscale up --hostname=<hub-name>
```

`tailscale up` prints a login link. Open it on any device, approve the Pi, and it joins your tailnet.

```bash
tailscale status          # the Pi and your other devices
```

## Publish the MCP port

The relay's MCP server listens on `127.0.0.1:8788` on the Pi, so nothing on your home network can reach it directly. `tailscale serve` puts an HTTPS front door on that port for your tailnet only.

> [!IMPORTANT]
> Run this only after `GROKKY_MCP_TOKEN` is set and the relay is running ([step 7](07-relay.md)). The token is what keeps other devices on your tailnet from driving Grokky.

```bash
sudo tailscale serve --bg --https=443 http://127.0.0.1:8788
tailscale serve status
```

`--bg` keeps it running across reboots. The status output shows your address, which looks like this.

```text
https://<hub-name>.<your-tailnet>/
|-- / proxy http://127.0.0.1:8788
```

The MCP endpoint is that address plus `/mcp`.

```text
https://<hub-name>.<your-tailnet>/mcp
```

Keep that address out of git, screenshots and chat. It is not a secret on its own, but there is no reason to hand it out.

## Turn it off

```bash
sudo tailscale serve --https=443 off
```

## What about Funnel?

`tailscale funnel` would put the endpoint on the public internet. The bearer token would still guard it, but I keep Grokky on the tailnet and suggest you do too. Agents that need to reach it can join the tailnet, which is the next best thing to living on your desk.
