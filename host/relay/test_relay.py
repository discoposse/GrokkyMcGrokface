#!/usr/bin/env python3
"""Tests for grokky_relay.py. No hardware and no network beyond 127.0.0.1.  Run: python3 host/relay/test_relay.py"""
import json, os, socket, subprocess, sys, threading, time, unittest, urllib.request
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import grokky_relay as gr


def cfg(**over):
    c = gr.load_config(path="/nonexistent", env={})
    c.update(over)
    return c


class FakeBoard:
    def __init__(self): self.sent, self.st = [], {"ok": True, "state": "idle", "uptime_s": 100}
    def send(self, m): self.sent.append(m); return {"ok": True}
    def status(self): return dict(self.st)


class FakeDesk:
    def __init__(self, items=None): self.list, self.posts = list(items or []), []
    def items(self): return list(self.list)
    def post(self, s, t):
        self.posts.append((s, t)); self.list = [f"9:00 AM  {s}  {t}"] + self.list[:5]; return True, {}


NOON = datetime(2026, 12, 1, 12, 0)
NIGHT = datetime(2026, 12, 1, 23, 30)


class Lines(unittest.TestCase):
    def test_parse(self):
        self.assertEqual(gr.parse_line("9:24 AM  Christie  Press watch: no new coverage today"),
                         ("9:24 AM", "Christie", "Press watch: no new coverage today"))
        self.assertEqual(gr.parse_line("10:05 PM  Night Owl  Invoice sent")[1], "Night Owl")
        self.assertEqual(gr.parse_line("odd line"), (None, "", "odd line"))

    def test_classify_real_lines(self):
        c = cfg()
        cases = {
            "Press watch: no new coverage today": "quiet",
            "Inbox watch: nothing new": "quiet",
            "Board check 8:57 AM, no card moves or comments": "quiet",
            "Calendar sync: no changes, both directions in sync": "quiet",
            "Junk archive done: 91 archived across 3 inboxes": "done",
            "Tuesday roundup posted, 8 items": "done",
            "Need your OK on the draft reply": "needs_you",
            "Draft ready for review": "needs_you",
            "Workspace billing failed, card declined": "error",
            "Calendar sync errored": "error",
            "Downloaded 3 reports": "done",
            "Drafting the weekly brief": "working",
        }
        for text, want in cases.items():
            self.assertEqual(gr.classify("X", text, c), want, text)

    def test_custom_rule_first(self):
        c = cfg(rules=[{"match": "roundup", "class": "quiet", "source": "Scout"}])
        self.assertEqual(gr.classify("Scout", "Tuesday roundup posted", c), "quiet")
        self.assertEqual(gr.classify("Other", "Tuesday roundup posted", c), "done")

    def test_new_lines(self):
        a = ["3", "2", "1"]
        self.assertEqual(gr.new_lines(None, a), [])
        self.assertEqual(gr.new_lines(a, a), [])
        self.assertEqual(gr.new_lines(a, ["4", "3", "2"]), ["4"])
        self.assertEqual(gr.new_lines(a, ["5", "4", "3"]), ["5", "4"])
        self.assertEqual(gr.new_lines(a, ["9", "8", "7"]), ["9", "8", "7"])
        self.assertEqual(gr.new_lines(["x", "a"], ["x", "x", "a"]), ["x"])   # the same line posted twice in a minute
        self.assertEqual(gr.new_lines([], ["1"]), ["1"])


class Limits(unittest.TestCase):
    def test_quiet_hours(self):
        c = cfg()
        self.assertTrue(gr.in_quiet_hours(c, NIGHT))
        self.assertTrue(gr.in_quiet_hours(c, datetime(2026, 12, 1, 7, 59)))
        self.assertFalse(gr.in_quiet_hours(c, datetime(2026, 12, 1, 8, 0)))
        self.assertFalse(gr.in_quiet_hours(c, NOON))
        self.assertFalse(gr.in_quiet_hours(cfg(quiet_hours=""), NIGHT))
        self.assertTrue(gr.in_quiet_hours(cfg(quiet_hours="12:00-13:00"), NOON))

    def test_gap_and_hourly(self):
        t = [1000.0]
        th = gr.Throttle(cfg(min_buzz_gap_seconds=60, max_buzzes_per_hour=3), clock=lambda: t[0])
        self.assertIsNone(th.why_not(NOON)); th.note()
        t[0] += 30; self.assertEqual(th.why_not(NOON), "too soon after the last buzz")
        t[0] += 40; th.note(); t[0] += 61; th.note(); t[0] += 61
        self.assertEqual(th.why_not(NOON), "hourly buzz limit")
        t[0] += 3600; self.assertIsNone(th.why_not(NOON))
        self.assertEqual(th.why_not(NIGHT), "quiet hours")


class RelayFlow(unittest.TestCase):
    def make(self, **over):
        c = cfg(quiet_hours="", **over)
        b, d = FakeBoard(), FakeDesk(["8:00 AM  RackN  old line"])
        return gr.Relay(c, b, d), b, d

    def test_starts_quiet_then_shows_new(self):
        r, b, d = self.make()
        r.poll_once(); self.assertEqual(b.sent, [])
        d.list.insert(0, "9:00 AM  Christie  Need your OK on the draft reply")
        r.poll_once()
        self.assertEqual(b.sent[-1], {"state": "waiting_on_you", "text": "Christie\nNeed your OK on the draft reply", "buzz": "double"})  # long firmware hold, no default ttl

    def test_quiet_lines_leave_face_alone(self):
        r, b, d = self.make()
        r.poll_once(); d.list.insert(0, "9:00 AM  RackN  Inbox watch: nothing new"); r.poll_once()
        self.assertEqual(b.sent, [])

    def test_most_urgent_wins_and_buzzes_once(self):
        r, b, d = self.make()
        r.poll_once()
        d.list[:0] = ["9:02 AM  News  Roundup posted", "9:01 AM  Infra  Backup failed", "9:00 AM  Christie  Junk archive done"]
        r.poll_once()
        self.assertEqual(len(b.sent), 1)
        self.assertEqual(b.sent[0]["state"], "error"); self.assertEqual(b.sent[0]["buzz"], "alert")

    def test_gap_silences_second_buzz_but_shows_face(self):
        r, b, d = self.make()
        r.poll_once()
        d.list.insert(0, "9:00 AM  A  Report done"); r.poll_once()
        d.list.insert(0, "9:00 AM  B  Other report done"); r.poll_once()
        self.assertEqual(b.sent[0].get("buzz"), "chirp"); self.assertEqual(b.sent[0].get("ttl"), 120)
        self.assertNotIn("buzz", b.sent[1]); self.assertEqual(b.sent[1]["state"], "done"); self.assertEqual(b.sent[1].get("ttl"), 120)

    def test_night_is_silent(self):
        r, b, d = self.make()
        r.cfg["quiet_hours"] = "22:00-08:00"
        r.show("Christie", "Need your OK", "needs_you", now_dt=NIGHT)
        self.assertNotIn("buzz", b.sent[-1]); self.assertEqual(b.sent[-1]["state"], "waiting_on_you")

    def test_silent_and_ignored_sources(self):
        r, b, d = self.make(silent_sources=["Christie"], ignore_sources=["Mini"])
        r.poll_once()
        d.list[:0] = ["9:01 AM  Mini  Need your OK"]; r.poll_once()
        self.assertEqual(b.sent, [])
        d.list[:0] = ["9:02 AM  Christie  Junk archive done"]; r.poll_once()
        self.assertNotIn("buzz", b.sent[-1])

    def test_tap_acknowledges_needs_you(self):
        r, b, d = self.make()
        r.show("Christie", "Need your OK", "needs_you")
        self.assertTrue(r.waiting)
        b.st.update(uptime_s=160, last_event="tap", last_event_age_s=5)   # tapped at 155, face shown at 100
        r.check_ack_and_remind()
        self.assertIsNone(r.waiting)
        self.assertEqual(b.sent[-1], {"state": "done", "text": "Got it", "ttl": 5})

    def test_old_tap_does_not_count(self):
        r, b, d = self.make()
        b.st.update(uptime_s=100, last_event="tap", last_event_age_s=40)  # tapped at 60, before the face
        r.show("Christie", "Need your OK", "needs_you")
        r.check_ack_and_remind()
        self.assertTrue(r.waiting)

    def test_reminders(self):
        t = [5000.0]
        c = cfg(quiet_hours="", remind_minutes=10, max_reminders=2, min_buzz_gap_seconds=0)
        b = FakeBoard(); r = gr.Relay(c, b, FakeDesk(), clock=lambda: t[0])
        r.show("Christie", "Need your OK", "needs_you")
        r.check_ack_and_remind(); self.assertEqual(len(b.sent), 1)
        for _ in range(3):
            t[0] += 601; r.check_ack_and_remind()
        self.assertEqual([m for m in b.sent if m.get("cmd") == "buzz"], [{"cmd": "buzz", "pattern": "double"}] * 2)


class McpTools(unittest.TestCase):
    def setUp(self):
        c = cfg(quiet_hours="")
        self.b, self.d = FakeBoard(), FakeDesk()
        self.r = gr.Relay(c, self.b, self.d)
        self.m = gr.Mcp(self.r)

    def call(self, name, args):
        return self.m.rpc({"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": name, "arguments": args}})["result"]

    def test_initialize_and_list(self):
        init = self.m.rpc({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}})
        self.assertEqual(init["result"]["serverInfo"]["name"], "grokky")
        names = [t["name"] for t in self.m.rpc({"jsonrpc": "2.0", "id": 2, "method": "tools/list"})["result"]["tools"]]
        self.assertEqual(names, ["set_face", "post_status", "buzz", "get_state"])
        self.assertIsNone(self.m.rpc({"jsonrpc": "2.0", "method": "notifications/initialized"}))

    def test_set_face(self):
        out = self.call("set_face", {"state": "excited", "text": "Hi", "buzz": "hello"})
        self.assertFalse(out["isError"])
        self.assertEqual(self.b.sent[-1], {"state": "excited", "text": "Hi", "buzz": "hello", "ttl": 120})
        out = self.call("set_face", {"state": "done", "text": "Stay", "ttl": 30})
        self.assertFalse(out["isError"])
        self.assertEqual(self.b.sent[-1], {"state": "done", "text": "Stay", "ttl": 30})
        out = self.call("set_face", {"state": "working", "text": "On it"})
        self.assertFalse(out["isError"])
        self.assertEqual(self.b.sent[-1], {"state": "working", "text": "On it"})
        self.assertTrue(self.call("set_face", {"state": "bogus"})["isError"])

    def test_post_status_goes_through_deskboard_then_poller(self):
        self.r.poll_once()
        out = self.call("post_status", {"source": "Podcast", "text": "Need your OK on the guest"})
        self.assertEqual(out["structuredContent"]["posted"], "deskboard")
        self.assertEqual(self.b.sent, [])                 # nothing sent straight to the board
        self.r.poll_once()
        self.assertEqual(self.b.sent[-1]["state"], "waiting_on_you")

    def test_post_status_direct_when_deskboard_off(self):
        self.r.cfg["mcp"]["post_status_via_deskboard"] = False
        out = self.call("post_status", {"source": "Infra", "text": "NAS backup failed"})
        self.assertEqual(out["structuredContent"]["class"], "error")
        self.assertEqual(self.b.sent[-1]["state"], "error")

    def test_buzz_obeys_limits(self):
        self.assertTrue(self.call("buzz", {"pattern": "tap"})["structuredContent"]["played"])
        second = self.call("buzz", {"pattern": "tap"})["structuredContent"]
        self.assertFalse(second["played"]); self.assertEqual(second["reason"], "too soon after the last buzz")

    def test_get_state(self):
        s = self.call("get_state", {})["structuredContent"]
        self.assertEqual(s["board"]["state"], "idle"); self.assertIn("buzzes_left_this_hour", s)

    def test_unknown(self):
        self.assertEqual(self.m.rpc({"jsonrpc": "2.0", "id": 3, "method": "nope"})["error"]["code"], -32601)
        self.assertEqual(self.m.rpc({"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {"name": "x"}})["error"]["code"], -32602)


class StatusBoardMode(unittest.TestCase):
    def make(self, **over):
        self.t = [10000.0]
        c = cfg(quiet_hours="", min_buzz_gap_seconds=0)
        c["status_board"] = dict(c["status_board"], enabled=True, **over)
        self.b, self.d = FakeBoard(), FakeDesk()
        self.r = gr.Relay(c, self.b, self.d, clock=lambda: self.t[0])
        return self.r.sb

    def faces(self): return [m for m in self.b.sent if "state" in m]
    def last(self): return self.faces()[-1]
    def mcp(self, name, args):
        return gr.Mcp(self.r).rpc({"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": name, "arguments": args}})["result"]

    def test_off_by_default(self):
        self.assertIsNone(gr.Relay(cfg(), FakeBoard(), FakeDesk()).sb)

    def test_priority_name_line_and_buzz(self):
        sb = self.make()
        sb.update("Christie", "Junk archive done", "done")
        self.assertEqual(self.last(), {"state": "done", "text": "Christie\nJunk archive done", "ttl": 600, "buzz": "chirp"})
        sb.update("RackN", "Slack DM needs a look", "needs_you")
        self.assertEqual(self.last()["state"], "waiting_on_you"); self.assertEqual(self.last()["buzz"], "double")
        self.assertTrue(self.last()["text"].startswith("RackN\n"))
        n = len(self.faces())
        sb.update("Scout", "Roundup posted", "done")          # lower tier: screen and speaker stay put
        self.assertEqual(len(self.faces()), n)

    def test_rotation_within_a_tier(self):
        sb = self.make(rotate_seconds=9)
        sb.update("Christie", "A done", "done"); sb.update("Scout", "B done", "done")
        first = self.last()["text"]
        self.t[0] += 9; sb.tick(NOON); second = self.last()["text"]
        self.t[0] += 9; sb.tick(NOON); third = self.last()["text"]
        self.assertNotEqual(first, second); self.assertEqual(first, third)
        self.t[0] += 3; n = len(self.faces()); sb.tick(NOON)
        self.assertEqual(len(self.faces()), n)                     # nothing resent between turns

    def test_buzz_only_moving_up(self):
        sb = self.make()
        sb.update("A", "Report done", "done"); sb.update("A", "Second report done", "done")
        self.assertEqual([m.get("buzz") for m in self.faces()], ["chirp", None])
        sb.update("A", "Backup failed", "error")
        self.assertEqual(self.last()["buzz"], "alert")

    def test_tap_acks_needs_you_then_summary(self):
        sb = self.make()
        sb.tick(NOON)                                               # learns there is no old tap
        sb.update("Christie", "Need your OK on the reply", "needs_you")
        self.b.st.update(uptime_s=200, last_event="tap", last_event_age_s=1)
        self.t[0] += 2; sb.tick(NOON)
        self.assertEqual(self.last()["text"], "Christie\nGot it")
        self.t[0] += 5; sb.tick(NOON)
        self.assertEqual(self.last()["state"], "idle")
        self.assertTrue(self.last()["text"].startswith("1 bot quiet\nlast Christie "))
        n = len(self.faces()); self.t[0] += 2; sb.tick(NOON)
        self.assertEqual(len(self.faces()), n)                     # the same tap is not counted twice

    def test_old_tap_at_start_is_ignored(self):
        sb = self.make()
        self.b.st.update(uptime_s=200, last_event="tap", last_event_age_s=50)
        sb.update("Infra", "NAS backup failed", "error")
        sb.tick(NOON); self.t[0] += 2; sb.tick(NOON)
        self.assertEqual(self.last()["state"], "error")

    def test_error_holds_then_expires(self):
        sb = self.make()
        sb.update("Infra", "NAS backup failed", "error")
        self.t[0] += 59 * 60; sb.tick(NOON); self.assertEqual(self.last()["state"], "error")
        self.t[0] += 2 * 60; sb.tick(NOON); self.assertEqual(self.last()["state"], "idle")

    def test_working_and_done_expire_to_summary(self):
        sb = self.make()
        sb.update("A", "Drafting the brief", "working")
        self.t[0] += 9 * 60; sb.tick(NOON); self.assertEqual(self.last()["state"], "working")
        self.t[0] += 2 * 60; sb.tick(NOON); self.assertEqual(self.last()["state"], "idle")
        sb.update("B", "Report done", "done")
        self.t[0] += 4 * 60; sb.tick(NOON); self.assertEqual(self.last()["state"], "done")
        self.t[0] += 2 * 60; sb.tick(NOON)
        self.assertEqual(self.last()["state"], "idle"); self.assertTrue(self.last()["text"].startswith("2 bots quiet\nlast B "))

    def test_heartbeat_keeps_needs_you(self):
        sb = self.make()
        sb.update("Christie", "Need your OK", "needs_you")
        sb.update("Christie", "Board check, no card moves", "quiet")
        self.assertEqual(self.last()["state"], "waiting_on_you")
        sb.update("Christie", "Reply sent", "done")                # a real post from the same bot replaces it
        self.assertEqual(self.last()["state"], "done")

    def test_mcp_set_face_cannot_clobber(self):
        sb = self.make()
        sb.update("RackN", "Slack DM needs a look", "needs_you")
        out = self.mcp("set_face", {"state": "excited", "text": "Hi", "source": "Janus", "buzz": "hello"})
        self.assertFalse(out["isError"])
        self.assertEqual(self.last()["state"], "waiting_on_you")
        bots = {x["name"]: x["tier"] for x in self.mcp("get_state", {})["structuredContent"]["status_board"]["bots"]}
        self.assertEqual(bots, {"RackN": "needs_you", "Janus": "done"})

    def test_mcp_set_face_shows_when_on_top(self):
        self.make()
        self.mcp("set_face", {"state": "working", "text": "Indexing", "progress": 40, "source": "Janus"})
        self.assertEqual(self.last(), {"state": "working", "text": "Janus\nIndexing", "ttl": 600, "progress": 40})

    def test_tile_lines_all_land(self):
        sb = self.make()
        self.d.list = ["8:00 AM  Old  old line"]; self.r.poll_once()
        self.d.list[:0] = ["9:02 AM  Scout  Roundup posted", "9:01 AM  Infra  Backup failed"]; self.r.poll_once()
        self.assertEqual(self.last()["state"], "error")
        stamps = {x["name"]: x["stamp"] for x in sb.snapshot()["bots"]}
        self.assertEqual(stamps, {"Scout": "9:02 AM", "Infra": "9:01 AM"})

    def test_short_names_and_night_dim(self):
        sb = self.make(names={"Research Assistant": "Research"})
        sb.update("Very Long Bot Name", "Done", "done")
        self.assertTrue(self.last()["text"].startswith("Very Long\n"))
        sb.update("Research Assistant", "Sent", "done")
        self.assertTrue(self.last()["text"].startswith("Research\n"))
        self.r.cfg["quiet_hours"] = "22:00-08:00"
        sb.tick(NIGHT); sb.tick(NOON)
        lights = [m["value"] for m in self.b.sent if m.get("cmd") == "brightness"]
        self.assertEqual(lights, [35, 255])

    def test_wider_rules(self):
        c = cfg()
        cases = {"Inbox watch: Slack DM needs a look": "needs_you", "Please review the draft": "needs_you",
                 "Awaiting your reply on pricing": "needs_you", "Starting nightly backup": "working",
                 "Deploy underway": "working", "Upload rejected by server": "error", "Build aborted": "error",
                 "Backup failed": "error", "Meetings refresh done, no changes": "quiet"}
        for text, want in cases.items():
            self.assertEqual(gr.classify("X", text, c), want, text)


def free_port():
    s = socket.socket(); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close(); return p


class EndToEnd(unittest.TestCase):
    """Mock board over HTTP, a fake Deskboard, the relay with MCP, and an MCP client over HTTP."""

    def setUp(self):
        self.board_port, self.desk_port, self.mcp_port = free_port(), free_port(), free_port()
        self.mock = subprocess.Popen([sys.executable, os.path.join(HERE, "..", "test", "mock_board.py"),
                                      "--http-port", str(self.board_port), "--version", "0.3.2"],
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        desk = {"items": ["8:00 AM  RackN  old line"]}
        class D(BaseHTTPRequestHandler):
            def log_message(self, *a): pass
            def _j(self, code, o):
                b = json.dumps(o).encode(); self.send_response(code); self.send_header("content-type", "application/json")
                self.send_header("content-length", str(len(b))); self.end_headers(); self.wfile.write(b)
            def do_GET(self):
                if self.path == "/api/widgets/botstatus": return self._j(200, {"id": "botstatus", "type": "list", "items": desk["items"]})
                self._j(404, {})
            def do_POST(self):
                if self.path == "/api/widgets/botstatus/post":
                    m = json.loads(self.rfile.read(int(self.headers["content-length"])))
                    desk["items"] = [f"9:00 AM  {m['source']}  {m['text']}"] + desk["items"][:5]
                    return self._j(200, {"id": "botstatus", "items": desk["items"]})
                self._j(404, {})
        self.desk = ThreadingHTTPServer(("127.0.0.1", self.desk_port), D)
        threading.Thread(target=self.desk.serve_forever, daemon=True).start()
        for _ in range(50):
            try: urllib.request.urlopen(f"http://127.0.0.1:{self.board_port}/status", timeout=0.5); break
            except Exception: time.sleep(0.1)
        env = {"GROKFACE_HOST": f"127.0.0.1:{self.board_port}", "GROKKY_DESKBOARD_URL": f"http://127.0.0.1:{self.desk_port}",
               "GROKKY_MCP_TOKEN": "test-token-not-real", "GROKKY_MCP_PORT": str(self.mcp_port)}
        c = gr.load_config(path="/nonexistent", env=env)
        c.update(quiet_hours="", poll_seconds=0.2, min_buzz_gap_seconds=0)
        c["mcp"]["enabled"] = True
        self.relay = gr.Relay(c, gr.Board(c), gr.Deskboard(c))
        self.srv = gr.start_mcp(self.relay)
        self.stop = threading.Event()
        threading.Thread(target=self.relay.run, args=(self.stop,), daemon=True).start()
        time.sleep(0.4)

    def tearDown(self):
        self.stop.set(); self.srv.shutdown(); self.desk.shutdown(); self.mock.kill(); self.mock.wait()

    def mcp(self, body, token="test-token-not-real"):
        req = urllib.request.Request(f"http://127.0.0.1:{self.mcp_port}/mcp", data=json.dumps(body).encode(), method="POST",
                                     headers={"content-type": "application/json", "accept": "application/json, text/event-stream",
                                              **({"authorization": f"Bearer {token}"} if token else {})})
        try:
            with urllib.request.urlopen(req, timeout=5) as r: return r.status, json.loads(r.read() or b"null")
        except urllib.error.HTTPError as e: return e.code, None

    def board_log(self):
        with urllib.request.urlopen(f"http://127.0.0.1:{self.board_port}/mock/log") as r: return json.loads(r.read())

    def test_flow(self):
        self.assertEqual(self.mcp({"jsonrpc": "2.0", "id": 1, "method": "tools/list"}, token=None)[0], 401)
        self.assertEqual(self.mcp({"jsonrpc": "2.0", "id": 1, "method": "tools/list"}, token="wrong")[0], 401)
        code, init = self.mcp({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18"}})
        self.assertEqual(code, 200); self.assertEqual(init["result"]["serverInfo"]["name"], "grokky")
        self.assertEqual(self.mcp({"jsonrpc": "2.0", "method": "notifications/initialized"})[0], 202)
        # a bot posts a status through MCP, it lands on the Deskboard tile, and the poller puts it on the face
        code, r = self.mcp({"jsonrpc": "2.0", "id": 2, "method": "tools/call",
                            "params": {"name": "post_status", "arguments": {"source": "Podcast", "text": "Need your OK on the guest"}}})
        self.assertEqual(r["result"]["structuredContent"]["posted"], "deskboard")
        for _ in range(30):
            if self.board_log()["faces"]: break
            time.sleep(0.1)
        lg = self.board_log()
        self.assertEqual(lg["faces"][-1]["state"], "waiting_on_you"); self.assertEqual(lg["buzzes"], ["double"])
        # tap the case: the relay sees it in /status and says "Got it"
        urllib.request.urlopen(urllib.request.Request(f"http://127.0.0.1:{self.board_port}/mock/tap", data=b"{}", method="POST"))
        for _ in range(30):
            if self.board_log()["faces"][-1].get("text") == "Got it": break
            time.sleep(0.1)
        self.assertEqual(self.board_log()["faces"][-1]["text"], "Got it")
        # buzz and get_state
        _, r = self.mcp({"jsonrpc": "2.0", "id": 3, "method": "tools/call", "params": {"name": "buzz", "arguments": {"pattern": "chirp"}}})
        self.assertTrue(r["result"]["structuredContent"]["played"])
        _, r = self.mcp({"jsonrpc": "2.0", "id": 4, "method": "tools/call", "params": {"name": "get_state", "arguments": {}}})
        self.assertEqual(r["result"]["structuredContent"]["board"]["v"], "0.3.2")


class McpOnly(unittest.TestCase):
    def test_env_off_clears_deskboard(self):
        c = gr.load_config(path="/nonexistent", env={"GROKKY_DESKBOARD_URL": "off"})
        self.assertEqual(c["deskboard_url"], "")

    def test_post_status_goes_straight_to_the_face(self):
        b, d = FakeBoard(), FakeDesk()
        r = gr.Relay(cfg(deskboard_url="", quiet_hours="", min_buzz_gap_seconds=0), b, d)
        out = gr.Mcp(r).rpc({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                             "params": {"name": "post_status", "arguments": {"source": "Scout", "text": "Deploy failed"}}})
        res = out["result"]["structuredContent"]
        self.assertEqual(res["posted"], "grokky"); self.assertEqual(res["class"], "error")
        self.assertEqual(d.posts, [])
        self.assertEqual(b.sent[-1]["state"], "error")

    def test_run_skips_polling(self):
        import threading
        d = FakeDesk(); d.items = lambda: (_ for _ in ()).throw(AssertionError("polled"))
        r = gr.Relay(cfg(deskboard_url=""), FakeBoard(), d)
        stop = threading.Event()
        th = threading.Thread(target=r.run, args=(stop,)); th.start()
        time.sleep(0.2); stop.set(); th.join(2)
        self.assertFalse(th.is_alive())


if __name__ == "__main__":
    unittest.main(verbosity=1)
