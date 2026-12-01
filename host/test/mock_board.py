#!/usr/bin/env python3
"""A pretend GrokkyMcGrokFace for testing the host CLI without hardware.

Speaks the firmware 0.3.0 protocol on a pseudo serial port (USB) and over HTTP (Wi-Fi).
  python3 mock_board.py --http-port 8999 --token ""     prints PTY=/dev/pts/N then serves
"""
import argparse, json, os, pty, threading, time, tty
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

ap = argparse.ArgumentParser()
ap.add_argument("--http-port", type=int, default=8999)
ap.add_argument("--token", default="")
ap.add_argument("--version", default="0.3.0")
ap.add_argument("--revert-bug", action="store_true", help="act like firmware 0.3.0 before the fix: faces sent over Wi-Fi drop straight back to idle")
args = ap.parse_args()

lock = threading.Lock()
board = {"state": "idle", "text": None, "wifi": {"status": "off", "host": "grokface.local", "token": bool(args.token)},
         "ssid": "", "token": args.token, "joined_at": None, "log": [],
         "buzz": {"volume": 60, "haptic": True, "haptic_hw": False, "ready": True}, "buzzes": [], "event": None}
BOOT = time.time()
BUZZES = {"tap": 70, "chirp": 220, "double": 360, "alert": 460, "long": 450, "hello": 270}
BUZZ_ALIASES = {"done": "chirp", "needs_you": "double", "waiting": "double", "waiting_on_you": "double", "error": "alert"}
NEW_BUZZ = tuple(int(x) for x in args.version.split(".")) >= (0, 3, 2)
STATES = {"idle", "thinking", "working", "waiting_on_you", "done", "error", "sleeping", "celebrate", "confused",
          "oooh", "smug", "stare", "grin", "nervous", "blank", "excited", "smirk"}

def wifi():
    w = dict(board["wifi"])
    if w["status"] == "connecting" and board["joined_at"] and time.time() > board["joined_at"]:
        board["wifi"].update(status="connected", ip=f"127.0.0.1:{args.http_port}", rssi=-58)
        w = dict(board["wifi"])
    w["token"] = bool(board["token"])
    return w

def status(ack):
    d = {"ok": True, "ack": ack, "state": board["state"], "v": args.version, "wifi": wifi(), "uptime_s": int(time.time() - BOOT)}
    if board["text"]: d["text"] = board["text"]
    if NEW_BUZZ: d["buzz"] = dict(board["buzz"])
    if board["event"]:
        d["last_event"] = board["event"][0]; d["last_event_age_s"] = int(time.time() - board["event"][1])
    return d

def handle(msg, from_net):
    with lock:
        board["log"].append(("net" if from_net else "usb", msg))
        cmd = msg.get("cmd")
        if cmd == "ping": return status("pong")
        if cmd == "wifi_status": return {"ok": True, "ack": "wifi_status", "wifi": wifi()}
        if cmd == "wifi_scan": return {"ok": True, "ack": "wifi_scan", "networks": [{"ssid": "HomeNet", "rssi": -50, "open": False}, {"ssid": "Cafe", "rssi": -80, "open": True}]}
        if cmd in ("wifi_set", "wifi_forget"):
            if from_net: return {"ok": False, "err": "usb_only"}
            if cmd == "wifi_forget":
                board["wifi"] = {"status": "off", "host": "grokface.local"}; board["token"] = ""; return {"ok": True, "ack": "wifi_forget", "wifi": wifi()}
            board["ssid"] = msg["ssid"]; board["token"] = msg.get("token", "")
            board["wifi"] = {"status": "connecting", "ssid": msg["ssid"], "host": msg.get("host", "grokface") + ".local"}
            if msg.get("pass") == "wrongpass":
                board["joined_at"] = None; board["wifi"].update(status="failed", reason="wrong_password")
            else:
                board["joined_at"] = time.time() + 2
            return {"ok": True, "ack": "wifi_set", "wifi": wifi()}
        if NEW_BUZZ and cmd == "buzz":
            p = msg.get("pattern")
            if p == "stop": return {"ok": True, "ack": "buzz", "pattern": "stop"}
            if p is not None:
                p = BUZZ_ALIASES.get(p, p)
                if p not in BUZZES: return {"ok": False, "err": "unknown_buzz"}
                board["buzzes"].append(p)
                return {"ok": True, "ack": "buzz", "pattern": p, "ms": BUZZES[p], "buzz": dict(board["buzz"])}
            board["buzzes"].append("tone")
            return {"ok": True, "ack": "buzz", "hz": msg.get("hz", 2700), "ms": msg.get("ms", 120), "buzz": dict(board["buzz"])}
        if NEW_BUZZ and cmd == "buzz_config":
            if "volume" in msg: board["buzz"]["volume"] = max(0, min(100, int(msg["volume"])))
            if "haptic" in msg: board["buzz"]["haptic"] = bool(msg["haptic"])
            return {"ok": True, "ack": "buzz_config", "buzz": dict(board["buzz"])}
        if cmd: return {"ok": False, "err": "unknown_cmd"}
        bz = msg.get("buzz")
        if bz is not None and NEW_BUZZ:
            bz = BUZZ_ALIASES.get(bz, bz)
            if bz != "none" and bz not in BUZZES: return {"ok": False, "err": "unknown_buzz"}
        st = msg.get("state")
        if st is None and "motion" in msg: return {"ok": True, "ack": "motion", "motion": msg["motion"]}
        if st not in STATES: return {"ok": False, "err": "unknown_state"}
        if bz and bz != "none" and NEW_BUZZ: board["buzzes"].append(bz)
        if args.revert_bug and from_net:
            board["state"], board["text"] = "idle", None     # accepted, then the stale-clock timeout fires
        else:
            board["state"], board["text"] = st, msg.get("text")
        return {"ok": True, "ack": st}

# ---- USB (pty)
master, slave = pty.openpty()
tty.setraw(slave)
print(f"PTY={os.ttyname(slave)}", flush=True)
def serial_loop():
    buf = b""
    os.write(master, (json.dumps({"hello": "grokface", "v": args.version}) + "\n").encode())
    while True:
        try: data = os.read(master, 1024)
        except OSError: time.sleep(0.05); continue
        buf += data
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            line = line.strip()
            if not line: continue
            try: msg = json.loads(line)
            except Exception: out = {"ok": False, "err": "bad_json"}
            else:
                os.write(master, b'{"event":"tap"}\n')   # an unrelated event before the reply, like a real tap
                out = handle(msg, False)
            os.write(master, (json.dumps(out) + "\n").encode())
threading.Thread(target=serial_loop, daemon=True).start()

# ---- Wi-Fi (HTTP)
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, code, obj):
        b = (json.dumps(obj) + "\n").encode()
        self.send_response(code); self.send_header("content-type", "application/json"); self.send_header("content-length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def tok(self):
        t = board["token"]
        return not t or self.headers.get("X-Grokface-Token") == t or parse_qs(urlparse(self.path).query).get("token", [""])[0] == t
    def do_GET(self):
        p = urlparse(self.path).path
        if p == "/status":
            with lock: d = status("status")
            return self.send(200, d)
        if p == "/mock/log":                      # test hook: what the board was asked to show and play
            with lock: return self.send(200, {"faces": [m for _, m in board["log"] if "state" in m], "buzzes": list(board["buzzes"])})
        self.send(404, {"ok": False, "err": "not_found"})
    def do_POST(self):
        if urlparse(self.path).path == "/mock/tap":   # test hook: someone tapped the case
            with lock: board["event"] = ("tap", time.time())
            return self.send(200, {"ok": True})
        if urlparse(self.path).path != "/cmd": return self.send(404, {"ok": False, "err": "not_found"})
        if not self.tok(): return self.send(401, {"ok": False, "err": "bad_token"})
        n = int(self.headers.get("content-length", 0)); body = self.rfile.read(n)
        try: msg = json.loads(body)
        except Exception: return self.send(400, {"ok": False, "err": "bad_json"})
        out = handle(msg, True)
        self.send(200 if out.get("ok") else 400, out)
ThreadingHTTPServer(("127.0.0.1", args.http_port), H).serve_forever()
