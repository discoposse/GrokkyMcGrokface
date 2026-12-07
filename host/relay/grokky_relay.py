#!/usr/bin/env python3
"""Grokky relay. Turns Grok Bot activity into faces and buzzes on Grokky McGrokface.

One process, one path to the board:
  * a poller reads the Deskboard "Bot status" tile, where your bots post a line when a job
    finishes, fails or needs you, and shows each new line on the face
  * an optional MCP server (streamable HTTP) lets Grok Bot agents set a face, post a status,
    play a buzz or read the face

Both go through the same Board client, the same rules and the same buzz limits and quiet hours.
Python 3.9 or newer, standard library only.

  python3 grokky_relay.py                     run the poller (and the MCP server if enabled)
  python3 grokky_relay.py --once --dry-run    read the tile once and print what it would do
  python3 grokky_relay.py --test-line "Scout|Need your OK on the draft reply"
  python3 grokky_relay.py --print-config

Settings come from a JSON file (default ~/.config/grokface/relay.json, see relay.example.json)
and then these environment variables, which win:
  GROKFACE_HOST          board address, e.g. grokface.local or a LAN number address
  GROKFACE_TOKEN         board token, only if one was set in wifi setup
  GROKKY_DESKBOARD_URL   Deskboard base URL, default http://127.0.0.1:8730. "off" means MCP only
  GROKKY_MCP_TOKEN       bearer token MCP clients must send. Setting it turns the MCP server on.
  GROKKY_MCP_BIND        address for the MCP server, default 127.0.0.1
  GROKKY_MCP_PORT        port for the MCP server, default 8788
Nothing secret belongs in this repo. Keep the config file and tokens on the host.
"""
import argparse, copy, hmac, json, os, re, sys, threading, time, urllib.error, urllib.request
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

try:
    from zoneinfo import ZoneInfo
except ImportError:  # pragma: no cover
    ZoneInfo = None

VERSION = "0.2.1"
STATES = ["idle", "thinking", "working", "waiting_on_you", "done", "error", "sleeping", "celebrate",
          "confused", "oooh", "smug", "stare", "grin", "nervous", "blank", "excited", "smirk"]
MOTIONS = ["auto", "none", "whoosh", "slide", "shake", "bounce", "lean", "nod"]
BUZZES = ["tap", "chirp", "double", "alert", "long", "hello"]

DEFAULTS = {
    "deskboard_url": "http://127.0.0.1:8730",
    "tile": "botstatus",
    "poll_seconds": 15,
    "board_host": "grokface.local",
    "board_token": "",
    "serve_port": 0,                 # set to 8787 to go through `grokface serve` on a USB host instead of Wi-Fi
    "timezone": "America/New_York",
    "quiet_hours": "22:00-08:00",    # no buzzing in this window. Empty string turns it off.
    "faces_in_quiet_hours": True,    # the face still changes at night, it just stays silent
    "min_buzz_gap_seconds": 60,
    "max_buzzes_per_hour": 10,
    "show_quiet": False,             # "nothing new" lines leave the face alone so it can fall asleep
    "remind_minutes": 0,             # re-buzz a needs-you face this often until the case is tapped. 0 is off.
    "max_reminders": 3,
    "ack_text": "Got it",
    "default_face_ttl": 120,     # done/excited/celebrate/grin/oooh stay this long when the caller omits ttl (firmware default is 20s)
    "ignore_sources": [],
    "silent_sources": [],            # shown on the face, never buzz
    "rules": [],                     # extra rules, checked before the built-in ones: {"match": "regex", "class": "done", "source": "optional"}
    "classes": {
        "needs_you": {"state": "waiting_on_you", "buzz": "double", "priority": 4},
        "error":     {"state": "error",          "buzz": "alert",  "priority": 3},
        "done":      {"state": "done",           "buzz": "chirp",  "priority": 2},
        "working":   {"state": "working",        "buzz": None,     "priority": 1},
        "quiet":     {"state": "idle",           "buzz": None,     "priority": 0},
    },
    "status_board": {                    # one face for every bot. Off unless "enabled" is true in relay.json
        "enabled": False,
        "rotate_seconds": 9,             # bots in the same tier take turns this often
        "tick_seconds": 1,
        "tap_check_seconds": 2,          # how often the board is asked for its last tap
        "done_minutes": 5,
        "working_minutes": 10,           # a working line with no update for this long counts as gone
        "error_max_minutes": 60,         # an error stays until tapped, at most this long
        "needs_you_max_minutes": 0,      # 0 means until tapped or the same bot posts again
        "name_max": 10,                  # line 1 is the bot name, cut to this many characters
        "names": {},                     # optional short names, {"Research Assistant": "Research"}
        "face_ttl_seconds": 600,         # each face sent carries this ttl, so a stopped relay never leaves it stuck
        "keepalive_seconds": 240,        # resend the face on screen this often
        "forget_hours": 24,              # bots silent this long drop out of the idle summary
        "dim_at_night": True,            # use the board brightness command during quiet hours
        "day_brightness": 255,
        "night_brightness": 35,
    },
    "mcp": {
        "enabled": False,
        "bind": "127.0.0.1",
        "port": 8788,
        "token": "",
        "post_status_via_deskboard": True,   # post_status goes to the Deskboard tile, and the poller shows it
        "allow_unthrottled_buzz": False,     # the buzz tool obeys quiet hours and limits unless this is true
    },
}

# Built-in rules, first match wins. Checked against the status text, case-insensitive.
BUILTIN_RULES = [
    ("needs_you", r"\b(needs? (you|eric|your)|needs? (a |an )?(look|review|reply|response|answer|decision|sign[- ]?off)"
                  r"|needs? attention|(attention|review|input|reply) needed|please (review|look|check|confirm|approve|reply)"
                  r"|awaiting (you|your|eric|approval|review|reply)"
                  r"|waiting (on|for) (you|eric)|your (ok|okay|call|go|yes|review|approval|input)"
                  r"|approv\w*|sign[- ]?off|decide|decision|action needed|blocked|reply needed|ready for (you|review)"
                  r"|draft (card )?ready|say \"?(send|push) it)\b"),
    ("error", r"\b(fail(ed|ing|s|ure)?|errors?|errored|broken?|down|offline|declined|timed out|timeout"
              r"|couldn'?t|can'?t|cannot|unable|crash(ed)?|stuck|rejected|aborted|exception|denied|bounced|unreachable"
              r"|not responding)\b"),
    ("quiet", r"\b(nothing new|no new|no changes?|no card moves|no-?op|all clear|in sync|nothing to do|no action|quiet)\b"),
    ("working", r"\b(starting|started|running|working on|in progress|drafting|syncing now|kicked off|kicking off"
                r"|underway|processing|building|deploying|uploading|generating|researching|now syncing)\b"),
]
DEFAULT_CLASS = "done"   # bots post when a job finishes, so an unmatched line means "finished"
# Firmware keeps these for only 20 seconds unless a ttl is sent.
SHORT_HOLD_STATES = {"done", "celebrate", "excited", "grin", "oooh"}

def with_hold(msg, cfg):
    """Give short-lived faces enough time to be seen, unless the caller set ttl."""
    if "ttl" in msg or msg.get("state") not in SHORT_HOLD_STATES:
        return msg
    ttl = int(cfg.get("default_face_ttl") or 0)
    if ttl > 0:
        msg["ttl"] = ttl
    return msg

LINE_RE = re.compile(r"^\s*(\d{1,2}:\d{2}\s?[AaPp][Mm])\s{2,}(.+?)\s{2,}(.*\S)\s*$")


def log(*a):
    print(datetime.now().strftime("%H:%M:%S"), *a, flush=True)


# ------------------------------------------------------------------ config
def deep_merge(base, over):
    out = copy.deepcopy(base)
    for k, v in (over or {}).items():
        out[k] = deep_merge(out[k], v) if isinstance(v, dict) and isinstance(out.get(k), dict) else v
    return out


def load_config(path=None, env=None):
    env = os.environ if env is None else env
    cfg = copy.deepcopy(DEFAULTS)
    path = path or env.get("GROKKY_RELAY_CONFIG") or os.path.expanduser("~/.config/grokface/relay.json")
    if path and os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            cfg = deep_merge(cfg, json.load(f))
    if env.get("GROKFACE_HOST"): cfg["board_host"] = env["GROKFACE_HOST"]
    if env.get("GROKFACE_TOKEN"): cfg["board_token"] = env["GROKFACE_TOKEN"]
    if env.get("GROKKY_DESKBOARD_URL"):
        cfg["deskboard_url"] = "" if env["GROKKY_DESKBOARD_URL"].strip().lower() == "off" else env["GROKKY_DESKBOARD_URL"]
    if env.get("GROKKY_MCP_TOKEN"): cfg["mcp"]["token"] = env["GROKKY_MCP_TOKEN"]; cfg["mcp"]["enabled"] = True
    if env.get("GROKKY_MCP_BIND"): cfg["mcp"]["bind"] = env["GROKKY_MCP_BIND"]
    if env.get("GROKKY_MCP_PORT"): cfg["mcp"]["port"] = int(env["GROKKY_MCP_PORT"])
    return cfg


def redacted(cfg):
    c = copy.deepcopy(cfg)
    if c.get("board_token"): c["board_token"] = "(set)"
    if c["mcp"].get("token"): c["mcp"]["token"] = "(set)"
    return c


# ------------------------------------------------------------------ status lines
def parse_line(line):
    """'9:24 AM  Christie  Junk archive done' -> ('9:24 AM', 'Christie', 'Junk archive done')."""
    m = LINE_RE.match(line or "")
    if not m:
        return None, "", (line or "").strip()
    return m.group(1), m.group(2).strip(), m.group(3).strip()


def classify(source, text, cfg):
    for r in cfg.get("rules") or []:
        if r.get("source") and r["source"].lower() != (source or "").lower():
            continue
        if re.search(r.get("match", "(?!)"), text, re.I):
            return r.get("class", DEFAULT_CLASS)
    for cls, rx in BUILTIN_RULES:
        if re.search(rx, text, re.I):
            return cls
    return DEFAULT_CLASS


def new_lines(prev, items):
    """Lines in `items` (newest first) that were not there last time. Repeated identical lines count."""
    if prev is None:
        return []
    if not prev:
        return list(items)
    # find where the old list starts inside the new one: the longest suffix of new that is a prefix of old
    for start in range(len(items) + 1):
        tail = items[start:]
        if tail == prev[:len(tail)]:
            return items[:start]
    return list(items)


def face_text(source, text):
    return f"{source}\n{text}" if source else text


# ------------------------------------------------------------------ time and limits
def parse_hhmm(s):
    h, m = s.strip().split(":")
    return int(h) * 60 + int(m)


def in_quiet_hours(cfg, now=None):
    span = (cfg.get("quiet_hours") or "").strip()
    if not span:
        return False
    now = now or datetime.now(ZoneInfo(cfg["timezone"]) if ZoneInfo else None)
    a, b = (parse_hhmm(x) for x in span.split("-"))
    t = now.hour * 60 + now.minute
    return (a <= t < b) if a < b else (t >= a or t < b)


class Throttle:
    def __init__(self, cfg, clock=time.time):
        self.cfg, self.clock, self.times = cfg, clock, []

    def why_not(self, now_dt=None):
        """None if a buzz may play now, else a short reason."""
        if in_quiet_hours(self.cfg, now_dt):
            return "quiet hours"
        t = self.clock()
        self.times = [x for x in self.times if t - x < 3600]
        if self.times and t - self.times[-1] < self.cfg["min_buzz_gap_seconds"]:
            return "too soon after the last buzz"
        if len(self.times) >= self.cfg["max_buzzes_per_hour"]:
            return "hourly buzz limit"
        return None

    def note(self):
        self.times.append(self.clock())

    def left_this_hour(self):
        t = self.clock()
        return max(0, self.cfg["max_buzzes_per_hour"] - len([x for x in self.times if t - x < 3600]))


# ------------------------------------------------------------------ HTTP helpers
def http_json(method, url, body=None, headers=None, timeout=6):
    data = None if body is None else json.dumps(body).encode()
    h = {"accept": "application/json"}
    if data is not None: h["content-type"] = "application/json"
    h.update(headers or {})
    req = urllib.request.Request(url, data=data, method=method, headers=h)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.status, json.loads(r.read().decode() or "null")
    except urllib.error.HTTPError as e:
        try: return e.code, json.loads(e.read().decode() or "null")
        except Exception: return e.code, None


class Board:
    """The one way to the device. Wi-Fi (POST /cmd on the board) or the USB bridge (`grokface serve`)."""

    def __init__(self, cfg, dry_run=False):
        self.cfg, self.dry, self.lock = cfg, dry_run, threading.Lock()

    def _base(self):
        h = self.cfg["board_host"]
        return h if h.startswith("http") else f"http://{h}"

    def send(self, msg):
        if self.dry:
            log("dry-run, would send", json.dumps(msg))
            return {"ok": True, "dry_run": True}
        with self.lock:
            if self.cfg.get("serve_port"):
                code, r = http_json("POST", f"http://127.0.0.1:{self.cfg['serve_port']}/status", msg)
            else:
                hdr = {"x-grokface-token": self.cfg["board_token"]} if self.cfg.get("board_token") else {}
                code, r = http_json("POST", self._base() + "/cmd", msg, hdr)
        if code == 401:
            raise RuntimeError("the board wants a token (set GROKFACE_TOKEN)")
        return r or {"ok": False, "err": f"http {code}"}

    def status(self):
        if self.dry:
            return {"ok": True, "dry_run": True, "state": "idle"}
        with self.lock:
            if self.cfg.get("serve_port"):
                code, r = http_json("POST", f"http://127.0.0.1:{self.cfg['serve_port']}/status", {"cmd": "ping"})
            else:
                code, r = http_json("GET", self._base() + "/status")
        return r or {"ok": False, "err": f"http {code}"}


class Deskboard:
    def __init__(self, cfg):
        self.cfg = cfg

    def items(self):
        code, w = http_json("GET", f"{self.cfg['deskboard_url'].rstrip('/')}/api/widgets/{self.cfg['tile']}")
        if code != 200 or not isinstance(w, dict):
            raise RuntimeError(f"Deskboard tile read failed (HTTP {code})")
        return [str(x) for x in w.get("items") or []]

    def post(self, source, text):
        code, r = http_json("POST", f"{self.cfg['deskboard_url'].rstrip('/')}/api/widgets/{self.cfg['tile']}/post",
                            {"source": source, "text": text})
        return code == 200 or code == 201, r


# ------------------------------------------------------------------ the relay
class Relay:
    def __init__(self, cfg, board, deskboard, clock=time.time):
        self.cfg, self.board, self.desk, self.clock = cfg, board, deskboard, clock
        self.throttle = Throttle(cfg, clock)
        self.prev = None
        self.lock = threading.Lock()
        self.last = None             # what we last put on the face, for get_state
        self.waiting = None          # {"since_uptime": n, "reminders": k, "next_at": t} while a needs-you face waits
        self.last_event_key = None
        self.sb = StatusBoard(self) if cfg.get("status_board", {}).get("enabled") else None

    def _buzz_ok(self, buzz, force=False, now_dt=None):
        if not buzz:
            return None, None
        if force:
            return buzz, None
        why = self.throttle.why_not(now_dt)
        return (None, why) if why else (buzz, None)

    def show(self, source, text, cls, origin="deskboard", now_dt=None):
        """Put one classified status on the face, with its buzz when the limits allow."""
        if self.sb:
            return self.sb.update(source, text, cls, origin=origin, now_dt=now_dt)
        c = self.cfg["classes"].get(cls) or self.cfg["classes"][DEFAULT_CLASS]
        quiet_night = in_quiet_hours(self.cfg, now_dt)
        if cls == "quiet" and not self.cfg["show_quiet"]:
            log(f"skip  [{cls}] {source}: {text}")
            return {"ok": True, "skipped": "quiet line"}
        if quiet_night and not self.cfg["faces_in_quiet_hours"]:
            log(f"skip  [{cls}] {source}: {text} (quiet hours)")
            return {"ok": True, "skipped": "quiet hours"}
        buzz = None if source in self.cfg["silent_sources"] else c.get("buzz")
        buzz, why = self._buzz_ok(buzz, now_dt=now_dt)
        msg = {"state": c["state"], "text": face_text(source, text)}
        if buzz: msg["buzz"] = buzz
        r = self.board.send(with_hold(msg, self.cfg))
        if buzz and r.get("ok"): self.throttle.note()
        log(f"face  [{cls}] {source}: {text} -> {c['state']}" + (f" + {buzz}" if buzz else "") + (f" (no buzz: {why})" if why else ""))
        with self.lock:
            self.last = {"class": cls, "source": source, "text": text, "state": c["state"], "buzz": buzz,
                         "origin": origin, "at": datetime.now().isoformat(timespec="seconds")}
            if cls == "needs_you":
                st = self.board.status()
                self.waiting = {"since_uptime": st.get("uptime_s", 0), "reminders": 0,
                                "next_at": self.clock() + self.cfg["remind_minutes"] * 60}
            else:
                self.waiting = None
        return r

    def handle_items(self, items, now_dt=None):
        fresh = new_lines(self.prev, items)
        self.prev = list(items)
        if not fresh:
            return None
        if self.sb:                                  # every new line lands in the table, oldest first
            res = None
            for line in reversed(fresh):
                stamp, src, txt = parse_line(line)
                if src in self.cfg["ignore_sources"]:
                    continue
                res = self.sb.update(src, txt, classify(src, txt, self.cfg), stamp=stamp, now_dt=now_dt)
            return res
        parsed = []
        for i, line in enumerate(fresh):           # fresh is newest first
            _, src, txt = parse_line(line)
            if src in self.cfg["ignore_sources"]:
                continue
            cls = classify(src, txt, self.cfg)
            pri = (self.cfg["classes"].get(cls) or {}).get("priority", 0)
            parsed.append((pri, -i, src, txt, cls))
            if len(fresh) > 1: log(f"new   [{cls}] {src}: {txt}")
        if not parsed:
            return None
        pri, _, src, txt, cls = max(parsed)       # several at once: show the most urgent, newest on a tie
        return self.show(src, txt, cls, now_dt=now_dt)

    def check_ack_and_remind(self):
        """A tap on the case while a needs-you face waits counts as "seen". Reminders stop."""
        if not self.waiting:
            return
        st = self.board.status()
        ev, age, up = st.get("last_event"), st.get("last_event_age_s"), st.get("uptime_s")
        if ev in ("tap", "double_tap", "boot_short") and age is not None and up is not None:
            at = up - age
            key = (ev, at)
            if at >= self.waiting["since_uptime"] and key != self.last_event_key:
                self.last_event_key = key
                self.waiting = None
                self.board.send({"state": "done", "text": self.cfg["ack_text"], "ttl": 5})
                log("ack   tapped, needs-you cleared")
                return
        w = self.waiting
        if self.cfg["remind_minutes"] and w["reminders"] < self.cfg["max_reminders"] and self.clock() >= w["next_at"]:
            w["reminders"] += 1
            w["next_at"] = self.clock() + self.cfg["remind_minutes"] * 60
            buzz, why = self._buzz_ok("double")
            if buzz:
                self.board.send({"cmd": "buzz", "pattern": buzz}); self.throttle.note()
                log(f"remind needs-you, reminder {w['reminders']}")
            else:
                log(f"remind skipped ({why})")

    def poll_once(self):
        items = self.desk.items()
        if self.prev is None:
            self.prev = list(items)                # start quiet: lines already on the tile are old news
            log(f"start {len(items)} lines already on the tile, waiting for new ones")
            return None
        return self.handle_items(items)

    def run(self, stop):
        backoff = self.cfg["poll_seconds"]
        if self.sb:
            threading.Thread(target=self.sb.run, args=(stop,), name="board", daemon=True).start()
        if not self.cfg.get("deskboard_url"):     # MCP only: no tile to read, the board thread and MCP do the work
            log("start no deskboard_url, MCP only")
            stop.wait()
            return
        while not stop.is_set():
            try:
                self.poll_once()
                if not self.sb: self.check_ack_and_remind()
                backoff = self.cfg["poll_seconds"]
            except Exception as e:  # keep going, the board or Deskboard may be restarting
                log(f"warn  {e}")
                backoff = min(backoff * 2, 300)
            stop.wait(backoff)


# ------------------------------------------------------------------ status board (one face for every bot)
TIER_RANK = {"idle": 0, "done": 1, "working": 2, "error": 3, "needs_you": 4}
TIER_FACE = {"idle": "idle", "done": "done", "working": "working", "error": "error", "needs_you": "waiting_on_you"}
FACE_TIER = {"waiting_on_you": "needs_you", "error": "error", "working": "working", "thinking": "working",
             "idle": "idle", "sleeping": "idle"}          # every other face counts as done
TAP_EVENTS = ("tap", "double_tap", "boot_short")


class StatusBoard:
    """The latest status per bot, and what the one face shows.

    Priority is needs_you > error > working > done > idle. Bots in the top tier take turns every
    rotate_seconds. A bot buzzes only when it moves up a tier that is on screen. A tap acknowledges the
    needs-you or error face on screen. With nothing active the face shows a short summary."""

    def __init__(self, relay):
        self.r, self.cfg, self.sb = relay, relay.cfg, relay.cfg["status_board"]
        self.clock = relay.clock
        self.bots = {}
        self.lock = threading.RLock()
        self.shown, self.shown_at = None, 0.0
        self.rot_i, self.rot_at = 0, 0.0
        self.hold_until = 0.0
        self.tap_key, self.tap_seen, self.tap_at = None, False, -1e9
        self.last_up = None
        self.brightness = None

    def short(self, source):
        s = " ".join(str(source or "").split()) or "Bot"
        s = (self.sb.get("names") or {}).get(s, s)
        return s[: int(self.sb["name_max"])].rstrip()

    def stamp(self):
        tz = ZoneInfo(self.cfg["timezone"]) if ZoneInfo else None
        return datetime.now(tz).strftime("%I:%M %p").lstrip("0")

    def tier_of(self, e, now):
        if not e or e.get("acked") or (e.get("expires") and now >= e["expires"]):
            return "idle"
        return e["tier"]

    def life(self, tier):
        m = {"done": self.sb["done_minutes"], "working": self.sb["working_minutes"],
             "error": self.sb["error_max_minutes"], "needs_you": self.sb["needs_you_max_minutes"]}.get(tier) or 0
        return m * 60

    def active(self, now):
        return [e for e in self.bots.values() if self.tier_of(e, now) != "idle"]

    def top_tier(self, now):
        tiers = [self.tier_of(e, now) for e in self.active(now)]
        return max(tiers, key=TIER_RANK.get) if tiers else "idle"

    def summary(self, now):
        keep = self.sb["forget_hours"] * 3600
        seen = [e for e in self.bots.values() if not keep or now - e["seen"] < keep]
        if not seen:
            return ""
        last = max(seen, key=lambda e: e["seen"])
        return f"{len(seen)} bot{'s' if len(seen) != 1 else ''} quiet\nlast {last['name']} {last['stamp']}"

    def update(self, source, text, cls, origin="deskboard", state=None, progress=None, ttl=None,
               buzz=None, motion=None, stamp=None, now_dt=None):
        name = self.short(source)
        tier = "idle" if cls == "quiet" else (cls if cls in TIER_RANK else "done")
        text = " ".join(str(text or "").split())
        with self.lock:
            now = self.clock()
            old = self.bots.get(name)
            old_tier = self.tier_of(old, now)
            if cls == "quiet" and old_tier in ("needs_you", "error"):
                old["seen"], old["stamp"] = now, stamp or self.stamp()   # a heartbeat never clears a face that waits for you
                log(f"board [quiet] {name}: {text} (keeps {old_tier})")
                return {"ok": True, "tier": old_tier, "kept": True}
            life = int(ttl) if ttl else self.life(tier)
            self.bots[name] = {"name": name, "tier": tier, "state": state or TIER_FACE[tier], "text": text,
                               "progress": progress, "motion": motion, "at": now, "seen": now,
                               "stamp": stamp or self.stamp(), "acked": False, "origin": origin,
                               "expires": now + life if life and tier != "idle" else None}
            top = self.top_tier(now)
            on_top = tier != "idle" and tier == top
            want, why = None, None
            if on_top and TIER_RANK[tier] > TIER_RANK[old_tier]:
                pattern = buzz or (self.cfg["classes"].get(tier) or {}).get("buzz")
                if pattern and source not in self.cfg["silent_sources"]:
                    want, why = self.r._buzz_ok(pattern, now_dt=now_dt)
            res = self.render(focus=name if on_top else None, buzz=want, force=on_top)
            log(f"board [{tier}] {name}: {text}" + (f" + {want}" if want else "") + (f" (no buzz: {why})" if why else ""))
            return {"ok": bool((res or {"ok": True}).get("ok")), "tier": tier, "on_screen": on_top,
                    "buzz": want, "buzz_skipped": why}

    def render(self, focus=None, buzz=None, force=False):
        now = self.clock()
        if now < self.hold_until and not (focus or buzz):
            return None
        a = self.active(now)
        if not a:
            text = self.summary(now)
            key, msg, e = ("idle", text), ({"state": "idle", "text": text} if text else {"state": "idle"}), None
        else:
            top = self.top_tier(now)
            group = sorted((x for x in a if self.tier_of(x, now) == top), key=lambda x: x["name"].lower())
            names = [x["name"] for x in group]
            if focus in names:
                self.rot_i, self.rot_at = names.index(focus), now
            elif now - self.rot_at >= self.sb["rotate_seconds"]:
                self.rot_i, self.rot_at = self.rot_i + 1, now
            self.rot_i %= len(group)
            e = group[self.rot_i]
            msg = {"state": e["state"], "text": f"{e['name']}\n{e['text']}" if e["text"] else e["name"],
                   "ttl": int(self.sb["face_ttl_seconds"])}
            if e.get("progress") is not None: msg["progress"] = e["progress"]
            if focus == e["name"] and e.get("motion"): msg["motion"] = e["motion"]
            key = ("bot", e["name"], e["state"], e["text"], e.get("progress"))
        if buzz: msg["buzz"] = buzz
        stale = key[0] != "idle" and now - self.shown_at >= self.sb["keepalive_seconds"]
        if not (force or buzz or key != self.shown or stale):
            return None
        r = self.r.board.send(msg) or {}
        if buzz and r.get("ok"): self.r.throttle.note()
        self.shown, self.shown_at = key, now
        with self.r.lock:
            self.r.last = {"class": e["tier"] if e else "idle", "source": e["name"] if e else "summary",
                           "text": msg.get("text"), "state": msg["state"], "buzz": buzz, "origin": "status_board",
                           "at": datetime.now().isoformat(timespec="seconds")}
        return r

    def check_taps(self):
        st = self.r.board.status() or {}
        up, ev, age = st.get("uptime_s"), st.get("last_event"), st.get("last_event_age_s")
        if up is None:
            return
        if self.last_up is not None and up < self.last_up:      # the board restarted: repaint and set the light again
            self.shown, self.brightness, self.tap_key, self.tap_seen = None, None, None, False
        self.last_up = up
        key = (ev, up - age) if ev in TAP_EVENTS and age is not None else None
        same = key and self.tap_key and key[0] == self.tap_key[0] and abs(key[1] - self.tap_key[1]) <= 1
        if not self.tap_seen:                                     # the first look only learns the last old tap
            self.tap_key, self.tap_seen = key, True
            return
        if not key or same:
            return
        self.tap_key = key
        self.on_tap(ev)

    def on_tap(self, ev):
        now = self.clock()
        cur = self.shown
        if cur and cur[0] == "bot":
            e = self.bots.get(cur[1])
            if e and self.tier_of(e, now) in ("needs_you", "error"):
                e["acked"] = True
                self.r.board.send({"state": "done", "text": f"{e['name']}\n{self.cfg['ack_text']}", "ttl": 5})
                self.shown, self.shown_at, self.hold_until = ("ack", e["name"]), now, now + 4
                log(f"ack   tap cleared {e['name']} ({e['tier']})")
                return
        # any other tap woke the board or played its own double-tap face, so repaint shortly
        self.shown, self.hold_until = None, now + (3 if ev == "double_tap" else 0)

    def check_brightness(self, now_dt=None):
        if not self.sb.get("dim_at_night"):
            return
        want = int(self.sb["night_brightness"] if in_quiet_hours(self.cfg, now_dt) else self.sb["day_brightness"])
        if want != self.brightness:
            r = self.r.board.send({"cmd": "brightness", "value": want}) or {}
            if r.get("ok"):
                self.brightness = want
                log(f"light brightness {want}")

    def tick(self, now_dt=None):
        with self.lock:
            now = self.clock()
            if now - self.tap_at >= self.sb["tap_check_seconds"]:
                self.tap_at = now
                self.check_taps()
            self.check_brightness(now_dt)
            self.render()

    def run(self, stop):
        while not stop.is_set():
            try:
                self.tick()
            except Exception as e:  # the board may be rebooting or off Wi-Fi
                log(f"warn  board: {e}")
                stop.wait(5)
            stop.wait(self.sb["tick_seconds"])

    def snapshot(self):
        with self.lock:
            now = self.clock()
            return {"on_screen": list(self.shown) if self.shown else None,
                    "bots": [{"name": e["name"], "tier": self.tier_of(e, now), "posted": e["tier"], "text": e["text"],
                              "stamp": e["stamp"], "age_s": int(now - e["at"])}
                             for e in sorted(self.bots.values(), key=lambda x: -x["at"])]}


# ------------------------------------------------------------------ MCP server (streamable HTTP, JSON responses)
MCP_PROTOCOL = "2025-06-18"
TOOLS = [
    {"name": "set_face", "description": "Show a face on Grokky, the owner's desk status display. Optional short text (two lines fit), progress bar, motion and buzz.",
     "inputSchema": {"type": "object", "properties": {
         "state": {"type": "string", "enum": STATES},
         "text": {"type": "string", "maxLength": 120},
         "progress": {"type": "integer", "minimum": 0, "maximum": 100},
         "ttl": {"type": "integer", "minimum": 1, "maximum": 3600, "description": "seconds before the face falls back to idle"},
         "motion": {"type": "string", "enum": MOTIONS},
         "buzz": {"type": "string", "enum": BUZZES, "description": "subject to quiet hours and buzz limits"},
         "source": {"type": "string", "maxLength": 24, "description": "your short bot name, shown on line 1"}},
         "required": ["state"], "additionalProperties": False}},
    {"name": "post_status", "description": "Report a bot status line, the same kind bots post to the Deskboard Bot status tile. Grokky picks the face and buzz from the words (needs you, failed, done, nothing new). Plain text, no secrets, links or private mail.",
     "inputSchema": {"type": "object", "properties": {
         "text": {"type": "string", "maxLength": 120}, "source": {"type": "string", "maxLength": 24, "description": "your short bot name"}},
         "required": ["text", "source"], "additionalProperties": False}},
    {"name": "buzz", "description": "Play a buzz pattern on Grokky. tap, chirp (done), double (needs you), alert (error), long, hello. Silent in quiet hours or when the hourly limit is used up.",
     "inputSchema": {"type": "object", "properties": {"pattern": {"type": "string", "enum": BUZZES}},
                     "required": ["pattern"], "additionalProperties": False}},
    {"name": "get_state", "description": "Read what Grokky shows now, its firmware, the last status the relay showed, and whether buzzing is allowed right now.",
     "inputSchema": {"type": "object", "properties": {}, "additionalProperties": False}},
]


class Mcp:
    def __init__(self, relay):
        self.relay, self.cfg = relay, relay.cfg

    def call(self, name, a):
        r = self.relay
        if name == "set_face":
            if a.get("state") not in STATES: raise ValueError("unknown state")
            if a.get("buzz") and a["buzz"] not in BUZZES: raise ValueError("unknown buzz")
            if r.sb:                                 # one table for every bot, so nobody clobbers a waiting face
                st = a["state"]
                return {"board": r.sb.update(a.get("source") or "Bot", a.get("text") or "", FACE_TIER.get(st, "done"),
                                             origin="mcp", state=st, progress=a.get("progress"), ttl=a.get("ttl"),
                                             buzz=a.get("buzz"), motion=a.get("motion"))}
            msg = {"state": a["state"]}
            for k in ("text", "progress", "ttl", "motion"):
                if a.get(k) is not None: msg[k] = a[k]
            why = None
            if a.get("buzz"):
                if a["buzz"] not in BUZZES: raise ValueError("unknown buzz")
                b, why = r._buzz_ok(a["buzz"], force=self.cfg["mcp"]["allow_unthrottled_buzz"])
                if b: msg["buzz"] = b
            res = r.board.send(with_hold(msg, self.cfg))
            if msg.get("buzz") and res.get("ok"): r.throttle.note()
            with r.lock:
                r.last = {"class": None, "source": "mcp", "text": a.get("text"), "state": a["state"], "buzz": msg.get("buzz"),
                          "origin": "mcp", "at": datetime.now().isoformat(timespec="seconds")}
            return {"board": res, "buzz_skipped": why}
        if name == "post_status":
            src = " ".join(str(a.get("source", "")).split())[:24]
            txt = " ".join(str(a.get("text", "")).split())[:120]
            if not src or not txt: raise ValueError("source and text are required")
            if self.cfg["mcp"]["post_status_via_deskboard"] and self.cfg.get("deskboard_url"):
                try:
                    ok, _ = r.desk.post(src, txt)
                    if ok: return {"posted": "deskboard", "note": "Grokky shows it on the next poll"}
                except Exception as e:
                    log(f"warn  deskboard post failed, showing directly: {e}")
            cls = classify(src, txt, self.cfg)
            return {"posted": "grokky", "class": cls, "board": r.show(src, txt, cls, origin="mcp")}
        if name == "buzz":
            p = a.get("pattern")
            if p not in BUZZES: raise ValueError("unknown pattern")
            b, why = r._buzz_ok(p, force=self.cfg["mcp"]["allow_unthrottled_buzz"])
            if not b: return {"played": False, "reason": why}
            res = r.board.send({"cmd": "buzz", "pattern": b})
            if res.get("ok"): r.throttle.note()
            return {"played": bool(res.get("ok")), "board": res}
        if name == "get_state":
            st = r.board.status()
            keep = {k: st.get(k) for k in ("ok", "state", "text", "progress", "v", "uptime_s", "buzz", "last_event", "last_event_age_s") if k in st}
            with r.lock:
                out = {"board": keep, "last_shown": r.last, "waiting_for_tap": bool(r.waiting),
                       "quiet_hours": in_quiet_hours(self.cfg), "buzzes_left_this_hour": r.throttle.left_this_hour()}
            if r.sb:
                out["status_board"] = r.sb.snapshot()
            return out
        raise KeyError(name)

    def rpc(self, req):
        """One JSON-RPC message in, a reply dict out (None for notifications)."""
        mid, method, params = req.get("id"), req.get("method"), req.get("params") or {}
        ok = lambda result: {"jsonrpc": "2.0", "id": mid, "result": result}
        err = lambda code, m: {"jsonrpc": "2.0", "id": mid, "error": {"code": code, "message": m}}
        if mid is None:
            return None                           # notifications/initialized and friends
        if method == "initialize":
            want = params.get("protocolVersion") or MCP_PROTOCOL
            return ok({"protocolVersion": want if want in ("2025-06-18", "2025-03-26") else MCP_PROTOCOL,
                       "capabilities": {"tools": {"listChanged": False}},
                       "serverInfo": {"name": "grokky", "version": VERSION},
                       "instructions": "Grokky McGrokface is the owner's desk status face. Use post_status when a job finishes, fails or needs the owner. Keep text short and plain, no secrets or links."})
        if method == "ping":
            return ok({})
        if method == "tools/list":
            return ok({"tools": TOOLS})
        if method == "tools/call":
            name, args = params.get("name"), params.get("arguments") or {}
            try:
                out = self.call(name, args)
                return ok({"content": [{"type": "text", "text": json.dumps(out)}], "structuredContent": out, "isError": False})
            except KeyError:
                return err(-32602, f"unknown tool {name}")
            except Exception as e:
                return ok({"content": [{"type": "text", "text": f"Grokky could not do that: {e}"}], "isError": True})
        return err(-32601, f"method not found: {method}")


def make_mcp_handler(mcp, token):
    class H(BaseHTTPRequestHandler):
        server_version = "grokky-mcp"
        def log_message(self, *a): pass
        def _send(self, code, obj=None, extra=None):
            b = b"" if obj is None else (json.dumps(obj) + "\n").encode()
            self.send_response(code)
            if obj is not None: self.send_header("content-type", "application/json")
            self.send_header("content-length", str(len(b)))
            for k, v in (extra or {}).items(): self.send_header(k, v)
            self.end_headers(); self.wfile.write(b)
        def _authed(self):
            got = self.headers.get("authorization", "")
            return bool(token) and hmac.compare_digest(got.encode(), f"Bearer {token}".encode())
        def do_GET(self):
            if self.path == "/health": return self._send(200, {"ok": True})
            if self.path.startswith("/mcp"): return self._send(405, None, {"allow": "POST"})   # no server-initiated stream
            self._send(404, {"error": "not found"})
        def do_DELETE(self):
            self._send(405, None, {"allow": "POST"})
        def do_POST(self):
            if not self.path.startswith("/mcp"): return self._send(404, {"error": "not found"})
            if not self._authed(): return self._send(401, {"error": "unauthorized"}, {"www-authenticate": "Bearer"})
            n = int(self.headers.get("content-length") or 0)
            if n > 65536: return self._send(413, {"error": "too large"})
            try: body = json.loads(self.rfile.read(n) or b"null")
            except Exception: return self._send(400, {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "parse error"}})
            batch = body if isinstance(body, list) else [body]
            if not all(isinstance(m, dict) for m in batch):
                return self._send(400, {"jsonrpc": "2.0", "id": None, "error": {"code": -32600, "message": "invalid request"}})
            replies = [x for x in (mcp.rpc(m) for m in batch) if x is not None]
            if not replies: return self._send(202)
            self._send(200, replies if isinstance(body, list) else replies[0])
    return H


def start_mcp(relay):
    m = relay.cfg["mcp"]
    if not m.get("token"):
        raise SystemExit("MCP is on but GROKKY_MCP_TOKEN is not set. Set a long random token on the host, never in the repo.")
    srv = ThreadingHTTPServer((m["bind"], int(m["port"])), make_mcp_handler(Mcp(relay), m["token"]))
    threading.Thread(target=srv.serve_forever, name="mcp", daemon=True).start()
    log(f"mcp   listening on {m['bind']}:{m['port']} /mcp")
    return srv


# ------------------------------------------------------------------ main
def main(argv=None):
    ap = argparse.ArgumentParser(description="Grokky relay: Grok Bot activity to Grokky McGrokface")
    ap.add_argument("--config")
    ap.add_argument("--once", action="store_true", help="read the tile once, show the newest line, and exit")
    ap.add_argument("--dry-run", action="store_true", help="print what would be sent instead of sending")
    ap.add_argument("--mcp", action="store_true", help="also run the MCP server (needs GROKKY_MCP_TOKEN)")
    ap.add_argument("--no-mcp", action="store_true")
    ap.add_argument("--test-line", metavar="SOURCE|TEXT", help="classify one line, show it on the face and exit")
    ap.add_argument("--print-config", action="store_true")
    a = ap.parse_args(argv)
    cfg = load_config(a.config)
    if a.mcp: cfg["mcp"]["enabled"] = True
    if a.no_mcp: cfg["mcp"]["enabled"] = False
    if a.print_config:
        print(json.dumps(redacted(cfg), indent=2)); return 0
    relay = Relay(cfg, Board(cfg, a.dry_run), Deskboard(cfg))
    if a.test_line:
        src, _, txt = a.test_line.partition("|")
        if not txt: src, txt = "", src
        cls = classify(src.strip(), txt.strip(), cfg)
        print(json.dumps({"class": cls, "result": relay.show(src.strip(), txt.strip(), cls, origin="test")}))
        return 0
    if a.once:
        if not cfg.get("deskboard_url"):
            raise SystemExit("--once reads the Deskboard tile, and deskboard_url is empty")
        items = relay.desk.items()
        relay.prev = items[1:]                    # treat only the newest line as new
        r = relay.handle_items(items)
        print(json.dumps(r)); return 0
    stop = threading.Event()
    if cfg["mcp"]["enabled"]:
        start_mcp(relay)
    import signal
    for s in (signal.SIGINT, signal.SIGTERM):
        signal.signal(s, lambda *_: stop.set())
    log(f"grokky relay {VERSION}, tile {cfg['tile']} every {cfg['poll_seconds']}s, quiet hours {cfg['quiet_hours'] or 'off'}"
        + (", status board on" if relay.sb else ""))
    relay.run(stop)
    return 0


if __name__ == "__main__":
    sys.exit(main())
