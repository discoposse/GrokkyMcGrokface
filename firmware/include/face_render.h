#pragma once
// =====================================================================
//  grokface renderer. Pure drawing on a GFXcanvas16, no hardware calls,
//  so the same code builds for the board and for the desktop preview
//  tool in tools/sim/. State machine and serial live in main.cpp.
//
//  Layers, drawn back to front
//    1. motion layer  (whoosh, slide, slide-out, shake, bounce, lean, nod)
//    2. plate         (moves with the motion layer)
//    3. face          (eyes, lids, brows, mouth) built per state in buildFace()
//    4. extras        (thinking dots, sweat drop, "?" glyph, zzz, speed lines)
//    5. status text and progress bar (never move)
//
//  Every face is hand-built from rounded rects, circles, arcs and
//  triangles. No bitmaps.
// =====================================================================
#include <Adafruit_GFX.h>
#include <Fonts/FreeSans9pt7b.h>
#include <math.h>
#include "board_pins.h"
#include "config.h"
#include "face_style.h"

#if PLATE_ENABLED
#define COL_FACEBG COL_PLATE
#else
#define COL_FACEBG COL_BG
#endif

extern GFXcanvas16 *cv;

// ------------------------------------------------------------------ states
enum FaceState : uint8_t {
  ST_IDLE, ST_THINKING, ST_WORKING, ST_WAITING, ST_DONE, ST_ERROR, ST_SLEEPING, ST_CELEBRATE,
  ST_CONFUSED, ST_OOOH, ST_SMUG, ST_STARE, ST_GRIN, ST_NERVOUS, ST_BLANK, ST_EXCITED, ST_SMIRK,
  ST_COUNT
};
static const char *STATE_NAMES[ST_COUNT] = {
  "idle", "thinking", "working", "waiting_on_you", "done", "error", "sleeping", "celebrate",
  "confused", "oooh", "smug", "stare", "grin", "nervous", "blank", "excited", "smirk"};
static const char *STATE_TEXT[ST_COUNT] = {
  "", "Thinking", "Working", "Waiting on you", "Done", "Something went wrong", "", "",
  "", "", "", "", "", "", "", "", ""};

struct Alias { const char *name; uint8_t state; };
static const Alias STATE_ALIASES[] = {
  {"waiting", ST_WAITING}, {"waiting_on_eric", ST_WAITING}, {"attention", ST_WAITING},
  {"sleep", ST_SLEEPING}, {"happy", ST_DONE}, {"nice", ST_CELEBRATE}, {"react_nice", ST_CELEBRATE},
  {"huh", ST_CONFUSED}, {"what", ST_CONFUSED}, {"puzzled", ST_CONFUSED},
  {"ooh", ST_OOOH}, {"impressed", ST_OOOH}, {"bateman", ST_OOOH}, {"sigma", ST_OOOH},
  {"halfsmile", ST_SMUG}, {"intense", ST_STARE}, {"glare", ST_STARE},
  {"card", ST_GRIN}, {"business_card", ST_GRIN}, {"forced", ST_GRIN},
  {"sweat", ST_NERVOUS}, {"sweating", ST_NERVOUS}, {"dead", ST_BLANK}, {"dead_eyes", ST_BLANK}, {"empty", ST_BLANK},
  {"hype", ST_EXCITED}, {"wow", ST_EXCITED}, {"eyebrow", ST_SMIRK}, {"brow", ST_SMIRK}};

static int parseState(const char *s) {
  for (int i = 0; i < ST_COUNT; i++) if (!strcmp(s, STATE_NAMES[i])) return i;
  for (size_t i = 0; i < sizeof(STATE_ALIASES) / sizeof(STATE_ALIASES[0]); i++)
    if (!strcmp(s, STATE_ALIASES[i].name)) return STATE_ALIASES[i].state;
  return -1;
}

static uint32_t defaultHold(FaceState s) {
  switch (s) {
    case ST_IDLE: case ST_SLEEPING: return 0;
    case ST_DONE: case ST_CELEBRATE: return DONE_HOLD_MS;
    case ST_WAITING: return WAITING_HOLD_MS;
    case ST_OOOH: case ST_EXCITED: case ST_GRIN: return REACT_HOLD_MS;
    case ST_CONFUSED: case ST_SMUG: case ST_STARE: case ST_NERVOUS: case ST_BLANK: case ST_SMIRK: return EXPR_HOLD_MS;
    default: return ACTIVE_HOLD_MS;
  }
}

// ------------------------------------------------------------------ motions
enum Motion : uint8_t { MO_AUTO, MO_NONE, MO_WHOOSH, MO_SLIDE, MO_SHAKE, MO_BOUNCE, MO_LEAN, MO_NOD, MO_COUNT };
static const char *MOTION_NAMES[MO_COUNT] = {"auto", "none", "whoosh", "slide", "shake", "bounce", "lean", "nod"};
enum ExitMotion : uint8_t { EX_AUTO, EX_NONE, EX_SLIDEOUT, EX_COUNT };
static const char *EXIT_NAMES[EX_COUNT] = {"auto", "none", "slideout"};

static int parseMotion(const char *s) {
  for (int i = 0; i < MO_COUNT; i++) if (!strcmp(s, MOTION_NAMES[i])) return i;
  if (!strcmp(s, "slidein") || !strcmp(s, "slide_in")) return MO_SLIDE;
  return -1;
}
static int parseExit(const char *s) {
  for (int i = 0; i < EX_COUNT; i++) if (!strcmp(s, EXIT_NAMES[i])) return i;
  if (!strcmp(s, "slide") || !strcmp(s, "slide_out") || !strcmp(s, "whoosh")) return EX_SLIDEOUT;
  return -1;
}
// Entry motion a state gets when the message does not name one.
static Motion defaultMotion(FaceState s) {
  switch (s) {
    case ST_EXCITED: return MO_WHOOSH;
    case ST_ERROR: return MO_SHAKE;
    case ST_GRIN: return MO_BOUNCE;
    default: return MO_NONE;
  }
}
static ExitMotion defaultExit(FaceState s) { return s == ST_EXCITED ? EX_SLIDEOUT : EX_NONE; }

static float motionLength(Motion m) {
  switch (m) {
    case MO_WHOOSH: return WHOOSH_S;
    case MO_SLIDE: return SLIDE_S;
    case MO_SHAKE: return SHAKE_S;
    case MO_BOUNCE: return BOUNCE_S;
    case MO_LEAN: return LEAN_S;
    case MO_NOD: return NOD_S;
    default: return 0;
  }
}

// ------------------------------------------------------------------ helpers
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float clamp01(float t) { return t < 0 ? 0 : (t > 1 ? 1 : t); }
static inline float smooth01(float t) { t = clamp01(t); return t * t * (3 - 2 * t); }
static inline float easeOutCubic(float t) { t = clamp01(t) - 1; return t * t * t + 1; }
static inline float easeInCubic(float t) { t = clamp01(t); return t * t * t; }
static inline float easeOutBack(float t, float k = 2.2f) { t = clamp01(t) - 1; return 1 + (k + 1) * t * t * t + k * t * t; }
static inline float bump(float t) { t = clamp01(t); return sinf(t * PI); }   // 0 -> 1 -> 0

static uint16_t mix565(uint16_t a, uint16_t b, float t) {
  t = clamp01(t);
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return ((int)lerpf(ar, br, t) << 11) | ((int)lerpf(ag, bg, t) << 5) | (int)lerpf(ab, bb, t);
}

static void thickLine(float x0, float y0, float x1, float y1, int th, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0;
  int n = max(1, (int)(sqrtf(dx * dx + dy * dy) / 1.5f));
  int r = max(1, th / 2);
  for (int i = 0; i <= n; i++) {
    float t = (float)i / n;
    cv->fillCircle(lroundf(x0 + dx * t), lroundf(y0 + dy * t), r, c);
  }
}

// angles in degrees, 0 = right, 90 = down (screen coords)
static void thickArc(float cx, float cy, float r, float a0, float a1, int th, uint16_t c) {
  float r0 = a0 * DEG_TO_RAD, r1 = a1 * DEG_TO_RAD;
  int n = max(6, (int)(fabsf(r1 - r0) * r / 1.5f));
  int rr = max(1, th / 2);
  for (int i = 0; i <= n; i++) {
    float a = r0 + (r1 - r0) * i / n;
    cv->fillCircle(lroundf(cx + r * cosf(a)), lroundf(cy + r * sinf(a)), rr, c);
  }
}

static void pill(float cx, float cy, float w, float h, uint16_t c) {
  int iw = max(2, (int)lroundf(w)), ih = max(3, (int)lroundf(h));
  int r = (min(iw, ih) / 2) * EYE_ROUNDNESS / 100;
  cv->fillRoundRect(lroundf(cx - iw / 2.0f), lroundf(cy - ih / 2.0f), iw, ih, r, c);
}

// filled quad as two triangles
static void fillQuad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, uint16_t c) {
  cv->fillTriangle(lroundf(x0), lroundf(y0), lroundf(x1), lroundf(y1), lroundf(x2), lroundf(y2), c);
  cv->fillTriangle(lroundf(x0), lroundf(y0), lroundf(x2), lroundf(y2), lroundf(x3), lroundf(y3), c);
}

static int textW(const char *s) {
  int16_t x1, y1; uint16_t w, h;
  cv->getTextBounds(s, 0, 40, &x1, &y1, &w, &h);
  return w;
}

// piecewise keyframes: times kt[n], values kv[n], smoothstep between keys
static float keys(const float *kt, const float *kv, int n, float t) {
  if (t <= kt[0]) return kv[0];
  for (int i = 0; i < n - 1; i++)
    if (t < kt[i + 1]) return lerpf(kv[i], kv[i + 1], smooth01((t - kt[i]) / (kt[i + 1] - kt[i])));
  return kv[n - 1];
}

// ------------------------------------------------------------------ face model
enum EyeKind : uint8_t { EK_PILL, EK_HAPPY, EK_CLOSED, EK_X, EK_SPIRAL };
enum MouthKind : uint8_t { MK_NONE, MK_SMALL, MK_BIG, MK_FLAT, MK_O, MK_WAVY, MK_SMIRK, MK_PUCKER, MK_HALF, MK_GRIN };

// Everything numeric in here is eased frame to frame, so states blend into each other.
struct EyeP {
  float w, h;        // scale of EYE_W / EYE_H
  float dx, dy;      // px offset of this eye
  float lidTop;      // 0..1 of eye height hidden from the top (flat or tilted lid)
  float lidTilt;     // + = inner corner lower (angry), - = inner corner higher (worried)
  float lidBot;      // 0..1 cheek push-up from below (curved)
  float browA;       // brow visibility 0..1
  float browDy;      // px above the eye top, more negative = higher
  float browTilt;    // px, + = inner end lower (frown), - = inner end higher (worry)
};
struct Face {
  EyeP e[2];         // 0 = left, 1 = right (as seen on screen)
  float dx, dy;      // whole face offset, px
  float tilt;        // px, + = right side lower
  float mouthDx, mouthDy;
  float mouthW;      // width scale
  float mouthOpen;   // O size, grin height, smile depth
  float mouthSlant;  // px, + = right end lower
  float eyeDim;      // 0 = full FG, 1 = plate colour
  float jitter;      // px of random tremble
};
static const EyeP EYE0 = {1, 1, 0, 0, 0, 0, 0, 0, -10, 0};
static const Face FACE0 = {{EYE0, EYE0}, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0};

static void easeFace(Face &c, const Face &t, float k) {
  float *a = (float *)&c; const float *b = (const float *)&t;
  for (size_t i = 0; i < sizeof(Face) / sizeof(float); i++) a[i] = lerpf(a[i], b[i], k);
}

struct Look {      // discrete parts of a face
  EyeKind ek = EK_PILL;
  MouthKind mk = MK_SMALL;
  bool blink = true, glance = false, breathe = true;
  bool sparkle = false, question = false, sweat = false, celebTilt = false;
  bool dots = false, bar = false, zzz = false, ring = false;
  float ease = EASE;
};

// ------------------------------------------------------------------ render input
struct RenderIn {
  uint32_t now;
  FaceState state; uint32_t stateSince;
  Motion motion; uint32_t motionStart;
  bool exiting; FaceState exitState; uint32_t exitStateSince; uint32_t exitStart;
  int nLines; const char (*lines)[72]; int progress;
  uint8_t rxKind; uint32_t rxStart;
};
enum Reaction : uint8_t { RX_NONE, RX_POKE, RX_WAKE, RX_DIZZY };

// ------------------------------------------------------------------ renderer state
static Face curF = FACE0;
static float layoutT = 0;                          // 0 = compact, 1 = full screen
static uint32_t nextBlink = 3000, blinkStart = 0;
static uint32_t nextGlance = 6000, glanceStart = 0; static float glanceDir = 1;
static bool renderFirst = true;

static void faceReset() {
  curF = FACE0; layoutT = 1; nextBlink = 3000; blinkStart = 0; nextGlance = 6000; glanceStart = 0; renderFirst = true;
}

static float blinkFactor(uint32_t now) {
  if (!blinkStart && now >= nextBlink) blinkStart = now ? now : 1;
  if (blinkStart) {
    uint32_t e = now - blinkStart;
    if (e >= BLINK_MS) { blinkStart = 0; nextBlink = now + random(BLINK_MIN_GAP_MS, BLINK_MAX_GAP_MS); return 1; }
    float p = (float)e / BLINK_MS;
    float tri = p < 0.5f ? p * 2 : (1 - p) * 2;
    return 1.0f - 0.92f * tri;
  }
  return 1;
}

// idle glance: eyes drift to one side and come back
static float glanceOffset(uint32_t now) {
  if (!glanceStart && now >= nextGlance) { glanceStart = now ? now : 1; glanceDir = random(0, 2) ? 1.0f : -1.0f; }
  if (glanceStart) {
    float t = (now - glanceStart) / 1000.0f;
    if (t >= GLANCE_S) { glanceStart = 0; nextGlance = now + random(GLANCE_MIN_GAP_MS, GLANCE_MAX_GAP_MS); return 0; }
    float hold = smooth01(t / 0.18f) * (1 - smooth01((t - (GLANCE_S - 0.25f)) / 0.25f));
    return glanceDir * GLANCE_PX * hold;
  }
  return 0;
}

// ------------------------------------------------------------------ faces
// st = seconds in state, g = global seconds
static void buildFace(FaceState s, float st, float g, Face &f, Look &L) {
  f = FACE0; L = Look();
  switch (s) {
    case ST_IDLE: L.glance = true; break;

    case ST_THINKING:
      f.dx = 9 + 3 * sinf(g * 0.7f); f.dy = -9; for (auto &e : f.e) { e.w = 0.95f; e.h = 0.85f; }
      L.mk = MK_FLAT; L.dots = true; break;

    case ST_WORKING:
      f.dx = 10 * sinf(g * 1.3f); f.dy = 3; for (auto &e : f.e) e.h = 0.62f;
      L.mk = MK_FLAT; L.bar = true; break;

    case ST_WAITING:
      f.dy = -3; for (auto &e : f.e) { e.w = 1.08f; e.h = 1.18f; }
      L.mk = MK_O; L.ring = true; break;

    case ST_DONE:
    case ST_CELEBRATE:
      L.ek = EK_HAPPY; L.mk = MK_BIG; L.blink = false;
      if (st < CELEB_S) {
        // Smug "nice" beat: smirk, pucker, release into a slow smug smile with a head tilt.
        static const float KT[5] = {0, 0.4f, 1.0f, 1.5f, CELEB_S};
        static const float K_TILT[5] = {-3, 0, 5, 4, 0};
        static const float K_HL[5] = {0.6f, 0.40f, 0.45f, 0.5f, 0.5f};
        static const float K_HR[5] = {0.78f, 0.40f, 0.45f, 0.5f, 0.5f};
        static const float K_DX[5] = {-3, 0, 3, 4, 0};
        f.tilt = keys(KT, K_TILT, 5, st);
        f.e[0].h = keys(KT, K_HL, 5, st); f.e[1].h = keys(KT, K_HR, 5, st);
        for (auto &e : f.e) e.dy = EYE_H * 0.12f;
        f.dx = keys(KT, K_DX, 5, st);
        bool pop = st >= KT[1] && st < KT[2];
        f.dy = pop ? -2 : 0; if (pop) for (auto &e : f.e) e.w = 1.1f;
        L.ek = EK_PILL; L.celebTilt = true; L.ease = 0.45f;
        L.mk = (st < KT[1]) ? MK_SMIRK : (st < KT[2]) ? MK_PUCKER : MK_BIG;
      } else {
        f.dy = -fabsf(sinf(g * PI * 1.2f)) * 2;
      }
      break;

    case ST_ERROR: L.ek = EK_X; L.mk = MK_WAVY; L.blink = false; break;

    case ST_SLEEPING: L.ek = EK_CLOSED; L.mk = MK_NONE; L.blink = false; L.zzz = true; break;

    // ---- new expressions -------------------------------------------------
    case ST_CONFUSED: {
      // one brow up, uneven eyes, slanted mouth, small "?" and a slow head tilt
      float sway = sinf(g * 1.1f);
      f.tilt = 3 + 1.5f * sway; f.dx = -3;
      f.e[0].h = 0.72f; f.e[0].w = 0.95f; f.e[0].lidTop = 0.18f;
      f.e[1].h = 1.12f; f.e[1].w = 1.05f;
      f.e[0].browA = 1; f.e[0].browDy = -6; f.e[0].browTilt = 2;
      f.e[1].browA = 1; f.e[1].browDy = -16 - 2 * sway; f.e[1].browTilt = -3;
      f.mouthSlant = 4; f.mouthW = 0.8f; f.mouthDx = 4;
      L.mk = MK_FLAT; L.question = true;
    } break;

    case ST_OOOH: {
      // Bateman "oooh": brows climb, eyes widen, mouth rounds into an O,
      // head leans back, then a slow approving nod. Replays every OOOH_LOOP_S.
      float t = fmodf(st, OOOH_LOOP_S);
      static const float KT[7]   = {0,    0.35f, 0.8f, 1.4f, 2.1f, 2.8f, 3.6f};
      static const float BROW[7] = {-5,  -10,   -11,  -12,  -9,   -8,   -8};
      static const float BA[7]   = {0,    1,     1,    1,    1,    1,    1};
      static const float EH[7]   = {1,    1.22f, 1.2f, 1.1f, 1.0f, 1.05f, 1.05f};
      static const float OPEN[7] = {0,    0.25f, 1.0f, 1.15f, 0.8f, 0.9f, 0.9f};
      static const float DY[7]   = {0,   -2,    -3,   -7,    3,   -1,    0};
      static const float DX[7]   = {0,    0,     2,    5,    2,    1,    0};
      static const float TL[7]   = {0,    0,    -1,   -4,   -1,    0,    0};
      static const float LID[7]  = {0,    0,     0,    0,    0.1f, 0.06f, 0.05f};
      float bd = keys(KT, BROW, 7, t), ba = keys(KT, BA, 7, t), eh = keys(KT, EH, 7, t), lid = keys(KT, LID, 7, t);
      for (auto &e : f.e) { e.h = eh; e.w = 1.02f; e.browA = ba; e.browDy = bd; e.browTilt = -3; e.lidTop = lid; }
      f.mouthOpen = keys(KT, OPEN, 7, t); f.dy = keys(KT, DY, 7, t); f.dx = keys(KT, DX, 7, t); f.tilt = keys(KT, TL, 7, t);
      L.mk = f.mouthOpen < 0.12f ? MK_FLAT : MK_O; L.blink = t > 2.8f; L.ease = 0.5f;
    } break;

    case ST_SMUG:
      // smug half-smile: heavy lids, one side lifted, slow tilt
      f.tilt = -3 + sinf(g * 0.6f); f.dx = 2;
      for (auto &e : f.e) { e.h = 0.95f; e.lidTop = 0.42f; e.lidTilt = -0.06f; }
      f.e[1].lidTop = 0.36f; f.e[0].lidBot = 0.12f;
      f.mouthDx = 5; f.mouthOpen = 1;
      L.mk = MK_HALF; L.blink = true; break;

    case ST_STARE: {
      // intense stare: hard tilted lids, low frowning brows, no blinking, slow push in
      float push = smooth01(st / 3.0f);
      for (auto &e : f.e) { e.w = 1.0f + 0.06f * push; e.h = 1.08f; e.lidTop = 0.28f; e.lidTilt = 0.22f;
                            e.browA = 1; e.browDy = -4; e.browTilt = 7; }
      f.dy = 2 - 2 * push; f.mouthW = 0.7f;
      L.mk = MK_FLAT; L.blink = false; L.breathe = false;
    } break;

    case ST_GRIN:
      // forced business-card grin: cheeks pushed up, teeth, brows a little too high, tremble
      for (auto &e : f.e) { e.h = 0.95f; e.lidBot = 0.38f; e.browA = 1; e.browDy = -15; e.browTilt = -1; }
      f.mouthOpen = 1; f.mouthW = 1; f.jitter = 0.8f; f.dy = -2;
      L.mk = MK_GRIN; L.blink = false; break;

    case ST_NERVOUS: {
      // nervous sweat: worried brows, small darting eyes, wavy mouth, drop of sweat
      float dart = (fmodf(g, 2.4f) < 1.2f) ? -6.0f : 6.0f;
      for (auto &e : f.e) { e.w = 0.85f; e.h = 0.82f; e.dx = dart; e.browA = 1; e.browDy = -10; e.browTilt = -6; e.lidTilt = -0.15f; e.lidTop = 0.05f; }
      f.mouthW = 0.7f; f.jitter = 0.7f; f.dy = 1;
      L.mk = MK_WAVY; L.sweat = true; L.ease = 0.3f;
    } break;

    case ST_BLANK:
      // dead-eyed blank: flat lids, dimmed eyes, no breathing, rare blink, flat mouth
      for (auto &e : f.e) { e.h = 0.9f; e.lidTop = 0.3f; }
      f.eyeDim = 0.3f; f.mouthW = 0.85f;
      L.mk = MK_FLAT; L.breathe = false; L.blink = fmodf(st, 9.0f) > 8.6f; break;

    case ST_EXCITED:
      // wide-eyed excited: big eyes with catchlights, brows up, open smile, quick bounce
      for (auto &e : f.e) { e.w = 1.15f; e.h = 1.25f; e.browA = 1; e.browDy = -18; e.browTilt = -2; }
      f.mouthOpen = 1.15f; f.dy = -fabsf(sinf(g * PI * 1.6f)) * 3 - 2;
      L.mk = MK_BIG; L.sparkle = true; L.blink = false; break;

    case ST_SMIRK:
      // eyebrow-raise smirk: right brow way up, left eye narrowed, lopsided smile
      f.tilt = 2;
      f.e[0].lidTop = 0.35f; f.e[0].h = 0.9f; f.e[0].browA = 1; f.e[0].browDy = -5; f.e[0].browTilt = 3;
      f.e[1].h = 1.12f; f.e[1].browA = 1; f.e[1].browDy = -20 - 2 * bump(fmodf(st, 4.0f) / 0.6f); f.e[1].browTilt = -4;
      f.mouthDx = 3;
      L.mk = MK_SMIRK; break;

    default: break;
  }
}

// Reactions overlay on top of the current state.
static void applyReaction(const RenderIn &in, Face &f, Look &L, float &bobAdd) {
  float rt = (in.now - in.rxStart) / 1000.0f;
  if (in.rxKind == RX_POKE && rt < POKE_S) {
    L.ek = EK_HAPPY; L.mk = MK_BIG; L.blink = false; bobAdd -= fabsf(sinf(rt * PI / (POKE_S / 2))) * 8;
  } else if (in.rxKind == RX_WAKE && rt < WAKE_S) {
    L.ek = EK_PILL; L.mk = MK_SMALL; L.blink = false; f.dx = 0; f.dy = -2;
    for (auto &e : f.e) { e.w = 1.12f; e.h = 1.18f; e.lidTop = 0; }
    bobAdd -= sinf(rt / WAKE_S * PI) * 5;
  } else if (in.rxKind == RX_DIZZY && rt < DIZZY_S) {
    L.ek = EK_SPIRAL; L.mk = MK_WAVY; L.blink = false; L.celebTilt = false; f = FACE0;
    bobAdd += sinf(rt * 14) * 2.5f * (1 - rt / DIZZY_S);
  }
}

// Motion layer: returns the whole-face offset. trail > 0 while moving fast (for speed lines).
struct MotionOut { float x, y, tilt; float trail; int dir; };
static MotionOut motionAt(Motion m, float t) {
  MotionOut o = {0, 0, 0, 0, 1};
  switch (m) {
    case MO_WHOOSH: {
      float p = t / WHOOSH_S;
      o.x = -(LCD_W + 40) * (1 - easeOutBack(p, WHOOSH_OVERSHOOT));
      float v = (1 - clamp01(p)) * (1 - clamp01(p));
      o.trail = (p < 1) ? v : 0;
      o.y = -4 * bump(p);
    } break;
    case MO_SLIDE: { float p = t / SLIDE_S; o.x = -(LCD_W + 20) * (1 - easeOutCubic(p)); o.trail = p < 0.7f ? 0.4f * (1 - p) : 0; } break;
    case MO_SHAKE: { float p = clamp01(t / SHAKE_S); o.x = 7 * sinf(t * 34) * (1 - p); o.tilt = 2 * sinf(t * 34 + 1) * (1 - p); } break;
    case MO_BOUNCE: { float p = clamp01(t / BOUNCE_S); o.y = -fabsf(sinf(p * PI * 2.5f)) * 10 * (1 - p); } break;
    case MO_LEAN: { float b = bump(t / LEAN_S); o.x = 6 * b; o.y = -4 * b; o.tilt = -4 * b; } break;
    case MO_NOD: { float p = clamp01(t / NOD_S); o.y = 6 * sinf(p * PI * 2) * (1 - p) * (p < 1); } break;
    default: break;
  }
  return o;
}
static MotionOut exitAt(float t) {
  MotionOut o = {0, 0, 0, 0, 1};
  float p = clamp01(t / SLIDEOUT_S);
  o.x = (LCD_W + 40) * easeInCubic(p) - 8 * bump(p * 2.5f);   // small wind-up back, then off to the right
  o.trail = p > 0.25f ? p : 0; o.dir = -1;                     // lines trail on the left
  return o;
}

// "?" glyph built from an arc, a stem and a dot
static void drawQuestion(float x, float y, float S, uint16_t c) {
  int th = max(3, (int)lroundf(3.4f * S));
  float r = 7 * S;
  thickArc(x, y, r, 180, 395, th, c);
  float ex = x + r * cosf(395 * DEG_TO_RAD), ey = y + r * sinf(395 * DEG_TO_RAD);
  thickLine(ex, ey, x, y + r + 4 * S, th, c);
  cv->fillCircle(lroundf(x), lroundf(y + r + 10 * S), max(2, (int)lroundf(2.2f * S)), c);
}

// sweat drop: round bottom, pointed top
static void drawDrop(float x, float y, float r, uint16_t c) {
  cv->fillCircle(lroundf(x), lroundf(y), lroundf(r), c);
  cv->fillTriangle(lroundf(x - r * 0.92f), lroundf(y - r * 0.35f), lroundf(x + r * 0.92f), lroundf(y - r * 0.35f), lroundf(x), lroundf(y - r * 2.3f), c);
  cv->fillCircle(lroundf(x - r * 0.35f), lroundf(y - r * 0.1f), max(1, (int)lroundf(r * 0.28f)), mix565(c, COL_FG, 0.6f));
}

// speed lines behind a moving plate
static void drawSpeedLines(float plateX, float plateW, float plateY, float plateH, float trail, int dir, float S, uint16_t bg) {
  if (trail <= 0.02f) return;
  static const float LY[5] = {0.18f, 0.36f, 0.52f, 0.68f, 0.84f};
  static const float LL[5] = {0.7f, 1.0f, 0.55f, 0.9f, 0.6f};
  float edge = dir > 0 ? plateX : plateX + plateW;
  for (int i = 0; i < 5; i++) {
    float len = (40 + 70 * LL[i]) * trail * S;
    float y = plateY + plateH * LY[i];
    float gap = 6 + 4 * (i % 3);
    float x0 = edge - dir * gap, x1 = x0 - dir * len;
    uint16_t col = mix565(bg, i % 2 ? COL_DIM : COL_ACCENT, 0.35f + 0.5f * trail);
    int th = (i == 1 || i == 3) ? 4 : 3;
    thickLine(x0, y, x1, y, th, col);
  }
}

// ------------------------------------------------------------------ main render
static void renderFace(const RenderIn &in) {
  const uint32_t now = in.now;
  const float g = now / 1000.0f;

  // which face is on screen: the leaving one during a slide-out, else the current one
  const bool exiting = in.exiting && (now - in.exitStart) < (uint32_t)(SLIDEOUT_S * 1000);
  const FaceState s = exiting ? in.exitState : in.state;
  const float st = ((exiting ? now - in.exitStateSince : now - in.stateSince)) / 1000.0f;

  Face f; Look L;
  buildFace(s, st, g, f, L);
  float breath = sinf(g * TWO_PI / BREATH_PERIOD_S);
  float bob = L.breathe ? breath * BREATH_AMP_PX : 0;
  if (s == ST_WAITING) bob -= fabsf(sinf(g * PI / 1.4f)) * 4;
  if (s == ST_SLEEPING) bob = breath * BREATH_AMP_PX * 1.6f;
  if (!exiting) applyReaction(in, f, L, bob);

  if (L.glance) { float gx = glanceOffset(now); f.e[0].dx += gx; f.e[1].dx += gx; }

  // motion layer
  MotionOut mo = {0, 0, 0, 0, 1};
  if (exiting) mo = exitAt((now - in.exitStart) / 1000.0f);
  else {
    float mt = (now - in.motionStart) / 1000.0f;
    if (in.motion != MO_NONE && in.motion != MO_AUTO && mt < motionLength(in.motion) + 0.05f) mo = motionAt(in.motion, mt);
  }

  if (renderFirst) { curF = f; renderFirst = false; }
  easeFace(curF, f, L.ease);
  Face F = curF;
  if (F.jitter > 0.05f) { F.dx += (random(-100, 101) / 100.0f) * F.jitter; F.dy += (random(-100, 101) / 100.0f) * F.jitter * 0.6f; }
  float blink = L.blink ? blinkFactor(now) : 1.0f;

  cv->fillScreen(COL_BG);

  // layout: compact (text/progress present) or full screen (no text, no bar), eased between the two
  const bool wantFull = (in.nLines == 0 && in.progress < 0);
  layoutT = lerpf(layoutT, wantFull ? 1.0f : 0.0f, 0.2f);
  if (fabsf(layoutT - (wantFull ? 1.0f : 0.0f)) < 0.01f) layoutT = wantFull ? 1.0f : 0.0f;
  const float lt = layoutT;
  const float S = lerpf(1.0f, FULL_SCALE, lt);
  const float ox = mo.x, oy = mo.y * S;
  const float cx = SCREEN_CX + ox;
  const float eyeCY = lerpf(EYE_CY, FULL_EYE_CY, lt) + oy;
  const float mouthCY = lerpf(MOUTH_CY, FULL_MOUTH_CY, lt) + oy;
  const float eSpace = EYE_SPACING * S, eW = EYE_W * S, eH = EYE_H * S, eLine = EYE_LINE_W * S;
  const int mLine = max(2, (int)lroundf(MOUTH_LINE_W * S));
  const float tilt = F.tilt + mo.tilt;

  int pX = lroundf(lerpf(PLATE_X, FULL_PLATE_X, lt) + ox), pW = lroundf(lerpf(PLATE_W, FULL_PLATE_W, lt));
  int pH = lroundf(lerpf(PLATE_H, FULL_PLATE_H, lt)), pR = lroundf(lerpf(PLATE_R, FULL_PLATE_R, lt));
  int pY = lroundf(lerpf(PLATE_Y, FULL_PLATE_Y, lt) + oy) + (int)lroundf(bob * 0.4f);

  // speed lines and ghost plates sit behind the plate
  if (mo.trail > 0.02f) {
#if PLATE_ENABLED
    for (int k = 2; k >= 1; k--) {
      int gx = pX - mo.dir * lroundf(k * 22 * mo.trail * S);
      cv->fillRoundRect(gx, pY, pW, pH, pR, mix565(COL_BG, COL_PLATE, 0.22f * (3 - k) * mo.trail + 0.1f));
    }
#endif
    drawSpeedLines(pX, pW, pY, pH, mo.trail, mo.dir, S, COL_BG);
  }

#if PLATE_ENABLED
  cv->fillRoundRect(pX, pY, pW, pH, pR, COL_PLATE);
  if (L.ring) {
    uint16_t edge = mix565(COL_PLATE, COL_ACCENT, 0.5f + 0.5f * sinf(g * TWO_PI / 1.6f));
    cv->drawRoundRect(pX, pY, pW, pH, pR, edge);
    cv->drawRoundRect(pX + 1, pY + 1, pW - 2, pH - 2, pR - 1, edge);
  }
#endif

  const float bobS = bob * S;
  const float ey = eyeCY + F.dy * S + bobS;
  const uint16_t eyeCol = mix565(COL_FG, COL_FACEBG, F.eyeDim);
  const float rt = (now - in.rxStart) / 1000.0f;

  for (int i = 0; i < 2; i++) {
    const EyeP &E = F.e[i];
    const float side = i ? 1.0f : -1.0f;               // -1 left, +1 right
    const float x = cx + side * eSpace / 2.0f + (F.dx + E.dx) * S;
    const float yy = ey + side * tilt * 0.5f * S + E.dy * S;
    const float w = eW * E.w, h = eH * E.h * (L.ek == EK_PILL ? blink : 1);
    switch (L.ek) {
      case EK_PILL: {
        pill(x, yy, w, h, eyeCol);
        float top = yy - h / 2, bot = yy + h / 2, xl = x - w / 2 - 2, xr = x + w / 2 + 2;
        // top lid: line from outer to inner corner, fill everything above it with plate colour
        if (E.lidTop > 0.01f || fabsf(E.lidTilt) > 0.01f) {
          float yOut = top + h * (E.lidTop - E.lidTilt * 0.5f);   // outer corner
          float yIn = top + h * (E.lidTop + E.lidTilt * 0.5f);    // inner corner, next to the nose
          float yl = i ? yIn : yOut, yr = i ? yOut : yIn;
          fillQuad(xl, top - 3, xr, top - 3, xr, yr, xl, yl, COL_FACEBG);
        }
        // lower lid: a big plate-coloured circle pushing up from below (cheek)
        if (E.lidBot > 0.01f) {
          float R = w * 1.1f;
          cv->fillCircle(lroundf(x), lroundf(bot + R - h * E.lidBot), lroundf(R), COL_FACEBG);
        }
        if (L.sparkle && h > eH * 0.6f) {
          cv->fillCircle(lroundf(x + w * 0.18f), lroundf(yy - h * 0.2f), max(2, (int)lroundf(w * 0.17f)), COL_FACEBG);
          cv->fillCircle(lroundf(x - w * 0.12f), lroundf(yy + h * 0.05f), max(1, (int)lroundf(w * 0.07f)), COL_FACEBG);
        }
      } break;
      case EK_HAPPY: thickArc(x, yy + eH * 0.25f, eW * 0.75f * E.w, 200, 340, eLine, eyeCol); break;
      case EK_CLOSED: thickArc(x, yy - eH * 0.15f, eW * 0.7f, 25, 155, eLine - 2, COL_DIM); break;
      case EK_SPIRAL: {
        float wob = sinf(rt * 14 + i) * 3 * S * (1 - rt / DIZZY_S);
        for (int k = 0; k < 40; k++) {
          float fr = k / 39.0f, a = fr * TWO_PI * 2.2f + rt * 9.0f * (i ? -1 : 1);
          cv->fillCircle(lroundf(x + wob + fr * eW * 0.62f * cosf(a)), lroundf(yy + fr * eW * 0.62f * sinf(a)), max(1, (int)lroundf(1.6f * S)), eyeCol);
        }
      } break;
      case EK_X: {
        float sx = eW * 0.5f;
        thickLine(x - sx, yy - sx, x + sx, yy + sx, eLine - 1, eyeCol);
        thickLine(x - sx, yy + sx, x + sx, yy - sx, eLine - 1, eyeCol);
      } break;
    }
    // brow: a short thick bar above the eye. Drawn after lids so lids never cut it.
    if (E.browA > 0.04f && L.ek != EK_CLOSED) {
      float by = yy - eH * E.h * 0.5f + E.browDy * S;
      float bw = eW * 0.62f;
      float inX = x - side * bw, outX = x + side * bw;
      float inY = by + E.browTilt * 0.5f * S, outY = by - E.browTilt * 0.5f * S;
      thickLine(inX, inY, outX, outY, max(3, (int)lroundf(4.5f * S)), mix565(COL_FACEBG, COL_FG, E.browA));
    }
  }

  // mouth
  const float mx = cx + F.dx * S * 0.5f + F.mouthDx * S;
  const float my = mouthCY + bobS + F.dy * S * 0.4f + tilt * 0.4f * S + F.mouthDy * S;
  const float mw = F.mouthW;
  switch (L.mk) {
    case MK_SMALL: thickArc(mx, my - 12 * S, 14 * S * mw, 40, 140, mLine, COL_DIM); break;
    case MK_BIG: {
      float r = 20 * S * mw;
      if (F.mouthOpen > 1.05f) {   // open smile: lower half disc, drawn row by row
        float d = r * 0.9f, cy0 = my - 16 * S + 2 * S;
        for (int yy = 0; yy <= (int)d; yy++) {
          int hw = (int)sqrtf(d * d - (float)yy * yy);
          cv->drawFastHLine(lroundf(mx) - hw, lroundf(cy0) + yy, 2 * hw + 1, COL_ACCENT);
        }
      } else thickArc(mx, my - 16 * S, r, 25, 155, mLine + 1, COL_ACCENT);
    } break;
    case MK_FLAT: thickLine(mx - 11 * S * mw, my - F.mouthSlant * 0.5f * S, mx + 11 * S * mw, my + F.mouthSlant * 0.5f * S, mLine, COL_DIM); break;
    case MK_O: {
      float o = max(0.0f, F.mouthOpen);
      float ow = (6 + (s == ST_WAITING ? 5 : 10) * o) * 2 * S * 0.8f, oh = (6 + (s == ST_WAITING ? 7 : 13) * o) * 2 * S * (s == ST_WAITING ? 0.62f : 0.78f);
      cv->fillRoundRect(lroundf(mx - ow / 2), lroundf(my - oh / 2), lroundf(ow), lroundf(oh), lroundf(min(ow, oh) / 2), COL_DIM);
      float iw = ow * 0.5f, ih = oh * 0.55f;
      cv->fillRoundRect(lroundf(mx - iw / 2), lroundf(my - ih / 2), lroundf(iw), lroundf(ih), lroundf(min(iw, ih) / 2), COL_FACEBG);
    } break;
    case MK_SMIRK: for (int k = 0; k <= 16; k++) { float u = k / 8.0f - 1; cv->fillCircle(lroundf(mx + u * 14 * S * mw), lroundf(my - 6 * S - 4 * S * u + 3 * S * u * u), max(1, mLine / 2), COL_DIM); } break;
    case MK_HALF: for (int k = 0; k <= 18; k++) { float u = k / 9.0f - 1; float y = u > 0 ? -7 * u * u * F.mouthOpen : 0.6f * u * u; cv->fillCircle(lroundf(mx + u * 15 * S * mw), lroundf(my - 4 * S + y * S), max(1, mLine / 2), COL_DIM); }
                  cv->fillCircle(lroundf(mx + 17 * S * mw), lroundf(my - 12 * S * F.mouthOpen), max(1, mLine / 3), COL_DIM); break;
    case MK_PUCKER: cv->fillRoundRect(lroundf(mx - 5 * S), lroundf(my - 4 * S), lroundf(10 * S), lroundf(8 * S), lroundf(3.5f * S), COL_DIM); break;
    case MK_WAVY: for (int x = -14; x <= 14; x++) cv->fillCircle(lroundf(mx + x * S * mw), lroundf(my + 3 * S * sinf(x * 0.45f + (s == ST_NERVOUS ? g * 6 : 0))), max(1, mLine / 2), COL_DIM); break;
    case MK_GRIN: {
      float gw = 52 * S * mw, gh = 15 * S * F.mouthOpen;
      int x0 = lroundf(mx - gw / 2), y0 = lroundf(my - 8 * S - gh / 2), iw = lroundf(gw), ih = max(4, (int)lroundf(gh));
      int r = max(2, ih / 3);
      cv->fillRoundRect(x0, y0, iw, ih, r, COL_FG);
      int th = max(1, (int)lroundf(1.4f * S));
      cv->fillRect(x0 + 2, y0 + ih / 2 - th / 2, iw - 4, th, COL_DIM);
      for (int k = 1; k < 7; k++) { int tx = x0 + iw * k / 7; cv->fillRect(tx - th / 2, y0 + 1, th, ih - 2, COL_DIM); }
      cv->drawRoundRect(x0, y0, iw, ih, r, COL_DIM);
    } break;
    default: break;
  }

  // extras (kept sparse on purpose)
  if (L.dots) {
    const int dx[3] = {30, 42, 54}, dy[3] = {-6, -19, -34}, dr[3] = {3, 4, 6};
    for (int i = 0; i < 3; i++) {
      float a = 0.5f + 0.5f * sinf(g * 3.0f - i * 0.9f);
      cv->fillCircle(lroundf(cx + dx[i] * S), lroundf(eyeCY + dy[i] * S + bob * 0.4f), lroundf(dr[i] * S), mix565(COL_FACEBG, COL_ACCENT, 0.25f + 0.75f * a));
    }
  }
  if (L.bar) {
    int y = lroundf(mouthCY + 22 * S + bob * 0.4f);
    int x = lroundf(cx + 40 * S * sinf(g * 2.2f));
    cv->fillRoundRect(x - lroundf(13 * S), y, lroundf(26 * S), lroundf(4 * S), lroundf(2 * S), COL_ACCENT);
  }
  if (L.zzz) {
    cv->setFont(nullptr);
    for (int i = 0; i < 3; i++) {
      float ph = fmodf(g * 0.3f + i / 3.0f, 1.0f);
      cv->setTextSize(ph < 0.5f ? 1 : 2);
      cv->setTextColor(mix565(COL_DIM, COL_FACEBG, ph));
      cv->setCursor(lroundf(cx + (18 + ph * 26) * S), lroundf(eyeCY + (12 - ph * 40) * S));
      cv->print('z');
    }
    cv->setTextSize(1);
  }
  if (L.question) {
    float qb = sinf(g * 2.0f) * 2;
    drawQuestion(cx + eSpace / 2.0f + eW * 1.15f, eyeCY - eH * 0.55f + qb * S, S * 0.9f, COL_ACCENT);
  }
  if (L.sweat) {
    float ph = fmodf(g / SWEAT_PERIOD_S, 1.0f);
    float sx = cx + eSpace / 2.0f + eW * 1.05f;
    float sy = eyeCY - eH * 0.45f + ph * eH * 0.9f;
    uint16_t c = mix565(COL_ACCENT, COL_FACEBG, smooth01((ph - 0.7f) / 0.3f));
    drawDrop(sx, sy, 4.5f * S, c);
  }

  // status text (does not move with the motion layer)
  cv->setFont(&FreeSans9pt7b);
  cv->setTextSize(1);
  cv->setTextColor(s == ST_SLEEPING ? COL_DIM : COL_TEXT);
  for (int i = 0; i < in.nLines; i++) {
    int w = textW(in.lines[i]);
    int y = (in.nLines == 1) ? TEXT_Y_SINGLE : (i == 0 ? TEXT_Y1 : TEXT_Y2);
    cv->setCursor(SCREEN_CX - w / 2, y);
    cv->print(in.lines[i]);
  }
  if (in.progress >= 0) {
    cv->fillRoundRect(PROG_X, PROG_Y, PROG_W, PROG_H, PROG_H / 2, COL_TRACK);
    int w = PROG_W * in.progress / 100;
    if (w > 0) cv->fillRoundRect(PROG_X, PROG_Y, max(w, PROG_H), PROG_H, PROG_H / 2, COL_ACCENT);
  }
}
