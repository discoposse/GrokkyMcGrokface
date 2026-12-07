// Desktop preview of the grokface renderer. Runs the real face_render.h
// against an Adafruit GFX canvas and writes raw RGB565 frames.
//   sim <out_dir>
// Writes <out_dir>/<name>.raw: int32 w, h, frames, ms_per_frame, then frames (RGB565 little endian).
#include "Arduino.h"
#include <Adafruit_GFX.h>
#include <stdio.h>
#include <string>
#include "face_render.h"

GFXcanvas16 *cv = nullptr;

// mirrors setState() in main.cpp
struct Sim {
  FaceState state = ST_IDLE; uint32_t stateSince = 0;
  Motion motion = MO_NONE; uint32_t motionStart = 0;
  ExitMotion exitMotion = EX_NONE;
  bool exiting = false; FaceState exitState = ST_IDLE; uint32_t exitStateSince = 0, exitStart = 0;
  char lines[2][72] = {{0}, {0}}; int nLines = 0; int progress = -1;
  void set(FaceState s, uint32_t now, const char *text = nullptr, int prog = -1, Motion mo = MO_AUTO, ExitMotion ex = EX_AUTO) {
    bool changed = s != state;
    if (changed && exitMotion == EX_SLIDEOUT) { exiting = true; exitState = state; exitStateSince = stateSince; exitStart = now; }
    stateSince = now; state = s;
    nLines = 0; lines[0][0] = lines[1][0] = 0;
    if (text && *text) {                        // "\n" is a forced break, as in wrapText() on the board
      const char *nl = strchr(text, '\n');
      if (nl) { size_t n = (size_t)(nl - text) < 71 ? (size_t)(nl - text) : 71; strncpy(lines[0], text, n); lines[0][n] = 0;
                strncpy(lines[1], nl + 1, 71); nLines = 2; }
      else { strncpy(lines[0], text, 71); nLines = 1; }
    }
    progress = prog;
    exitMotion = ex == EX_AUTO ? defaultExit(s) : ex;
    Motion m = mo == MO_AUTO ? defaultMotion(s) : mo;
    if (exiting && m == MO_NONE) m = MO_SLIDE;
    if (changed || mo != MO_AUTO) { motion = m; motionStart = exiting ? exitStart + (uint32_t)(SLIDEOUT_S * 1000) : now; }
  }
  void tick(uint32_t now) { if (exiting && now - exitStart > (uint32_t)(SLIDEOUT_S * 1000)) exiting = false; }
  void frame(uint32_t now) {
    tick(now);
    RenderIn in;
    in.now = now; in.state = state; in.stateSince = stateSince; in.motion = motion; in.motionStart = motionStart;
    in.exiting = exiting; in.exitState = exitState; in.exitStateSince = exitStateSince; in.exitStart = exitStart;
    in.nLines = nLines; in.lines = lines; in.progress = progress; in.rxKind = RX_NONE; in.rxStart = 0;
    renderFace(in);
  }
};

struct Step { float at; FaceState s; const char *text; int prog; Motion mo; };

static void run(const char *dir, const char *name, float seconds, const Step *steps, int nSteps) {
  faceReset(); srand(7);
  Sim sim;
  const int fms = FRAME_MS;
  int frames = (int)(seconds * 1000 / fms);
  std::string path = std::string(dir) + "/" + name + ".raw";
  FILE *f = fopen(path.c_str(), "wb");
  int32_t hdr[4] = {LCD_W, LCD_H, frames, fms};
  fwrite(hdr, 4, 4, f);
  uint32_t t0 = 20000;          // pretend the board has been up a while
  sim.set(ST_IDLE, t0 - 5000);
  int k = 0;
  for (int i = 0; i < frames; i++) {
    uint32_t now = t0 + i * fms;
    while (k < nSteps && now >= t0 + (uint32_t)(steps[k].at * 1000)) { sim.set(steps[k].s, now, steps[k].text, steps[k].prog, steps[k].mo); k++; }
    sim.frame(now);
    fwrite(cv->getBuffer(), 2, LCD_W * LCD_H, f);
  }
  fclose(f);
  printf("%s %d frames\n", name, frames);
}

int main(int argc, char **argv) {
  const char *dir = argc > 1 ? argv[1] : ".";
  cv = new GFXcanvas16(LCD_W, LCD_H);
  cv->setTextWrap(false);
  for (int s = 0; s < ST_COUNT; s++) {
    Step st[1] = {{0.0f, (FaceState)s, nullptr, -1, MO_AUTO}};
    float len = 3.2f;
    if (s == ST_OOOH) len = 4.2f;
    if (s == ST_NERVOUS || s == ST_CONFUSED) len = 4.0f;
    if (s == ST_BLANK) len = 9.2f;                 // long enough to catch its rare blink
    if (s == ST_OOOH) len = 6.0f;                  // one full oooh loop
    run(dir, STATE_NAMES[s], len, st, 1);
  }
  // each motion on a fitting face, played twice so the GIF loops
  {
    struct M { const char *name; FaceState s; Motion m; };
    static const M ms[] = {{"motion_whoosh", ST_EXCITED, MO_WHOOSH}, {"motion_slide", ST_IDLE, MO_SLIDE},
                           {"motion_shake", ST_ERROR, MO_SHAKE}, {"motion_bounce", ST_GRIN, MO_BOUNCE},
                           {"motion_lean", ST_SMUG, MO_LEAN}, {"motion_nod", ST_IDLE, MO_NOD}};
    for (const M &m : ms) {
      Step st[2] = {{0.0f, m.s, nullptr, -1, m.m}, {1.7f, m.s, nullptr, -1, m.m}};
      run(dir, m.name, 3.4f, st, 2);
    }
    Step so[2] = {{0.0f, ST_EXCITED, nullptr, -1, MO_AUTO}, {1.6f, ST_IDLE, nullptr, -1, MO_AUTO}};
    run(dir, "motion_slideout", 2.8f, so, 2);
  }
  // excited whoosh in, hold, then slide out back to idle
  { Step st[2] = {{0.2f, ST_EXCITED, nullptr, -1, MO_AUTO}, {2.2f, ST_IDLE, nullptr, -1, MO_AUTO}}; run(dir, "seq_excited_whoosh_slideout", 3.4f, st, 2); }
  // layout switch with text and progress
  { Step st[2] = {{0.0f, ST_WORKING, "Drafting the brief", 40, MO_AUTO}, {1.6f, ST_SMUG, "Card looks great", -1, MO_AUTO}}; run(dir, "seq_compact_text", 3.2f, st, 2); }
  // the expression tour
  {
    static const FaceState tour[] = {ST_IDLE, ST_OOOH, ST_SMUG, ST_STARE, ST_GRIN, ST_NERVOUS, ST_BLANK, ST_EXCITED, ST_SMIRK, ST_CONFUSED, ST_IDLE};
    Step st[11];
    for (int i = 0; i < 11; i++) st[i] = {i * 2.6f, tour[i], nullptr, -1, MO_AUTO};
    run(dir, "tour_bateman", 11 * 2.6f, st, 11);
  }
  // status board mode, as the relay drives it: bot name on line 1, status on line 2 (docs/status/)
  {
    Step a[1] = {{0.0f, ST_WAITING, "Scout\nPR needs a look", -1, MO_AUTO}};   run(dir, "status_needs_you", 3.2f, a, 1);
    Step b[1] = {{0.0f, ST_ERROR, "Builder\nDeploy failed", -1, MO_AUTO}};      run(dir, "status_error", 3.2f, b, 1);
    Step c[1] = {{0.0f, ST_WORKING, "Scribe\nDrafting the post", 40, MO_AUTO}}; run(dir, "status_working", 3.2f, c, 1);
    Step d[1] = {{0.0f, ST_DONE, "Scout\nRoundup posted", -1, MO_AUTO}};        run(dir, "status_done", 3.2f, d, 1);
    Step e[1] = {{0.0f, ST_IDLE, "3 bots quiet\nlast Scout 9:26 AM", -1, MO_AUTO}}; run(dir, "status_idle", 3.2f, e, 1);
    // two bots in the done tier take turns (every 9 s on the board, sped up here)
    Step r[4] = {{0.0f, ST_DONE, "Scout\nRoundup posted", -1, MO_AUTO}, {2.4f, ST_DONE, "Scribe\nPost drafted", -1, MO_AUTO},
                 {4.8f, ST_DONE, "Scout\nRoundup posted", -1, MO_AUTO}, {7.2f, ST_DONE, "Scribe\nPost drafted", -1, MO_AUTO}};
    run(dir, "status_rotation", 9.6f, r, 4);
    // a tap on a needs-you face: "Got it", then the board falls back to the next tier
    Step t[3] = {{0.0f, ST_WAITING, "Scout\nPR needs a look", -1, MO_AUTO}, {2.4f, ST_DONE, "Scout\nGot it", -1, MO_AUTO},
                 {5.0f, ST_WORKING, "Scribe\nDrafting the post", 40, MO_AUTO}};
    run(dir, "status_tap_ack", 7.4f, t, 3);
    // the whole ladder, most urgent first, then quiet
    Step l[5] = {{0.0f, ST_WAITING, "Scout\nPR needs a look", -1, MO_AUTO}, {2.6f, ST_ERROR, "Builder\nDeploy failed", -1, MO_AUTO},
                 {5.2f, ST_WORKING, "Scribe\nDrafting the post", 40, MO_AUTO}, {7.8f, ST_DONE, "Scout\nRoundup posted", -1, MO_AUTO},
                 {10.6f, ST_IDLE, "3 bots quiet\nlast Scout 9:26 AM", -1, MO_AUTO}};
    run(dir, "status_ladder", 13.2f, l, 5);
  }
  return 0;
}
