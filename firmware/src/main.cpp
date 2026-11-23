// grokface firmware: animated status face for Grok Bot.
// Protocol: newline-delimited JSON over USB CDC (115200).
//   {"state":"working","text":"Drafting DDN brief","progress":40,"ttl":120}
//   {"cmd":"ping"}   {"cmd":"brightness","value":180}
// Reply: one JSON line, e.g. {"ok":true,"ack":"working","progress":40}

#include <Arduino.h>
#include <SPI.h>
#include <math.h>
#include <Adafruit_GFX.h>
#include <Fonts/FreeSans9pt7b.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include "board_pins.h"
#include "config.h"
#include "face_style.h"

#define FW_VERSION "0.1.0"

#if PLATE_ENABLED
#define COL_FACEBG COL_PLATE
#else
#define COL_FACEBG COL_BG
#endif

static GFXcanvas16 *cv = nullptr;

// ------------------------------------------------------------------ events (IMU + BOOT button)
enum Evt : uint8_t { EV_NONE, EV_TAP, EV_DOUBLE_TAP, EV_SHAKE };
static QueueHandle_t evq = nullptr;
static volatile uint8_t imuWho = 0;     // WHO_AM_I readback (expect 0x05)
static volatile bool imuOk = false;

static bool imuWrite(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(IMU_ADDR); Wire.write(reg); Wire.write(v);
  return Wire.endTransmission() == 0;
}
static bool imuRead(uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(IMU_ADDR); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  return Wire.requestFrom((int)IMU_ADDR, (int)n) == (int)n && Wire.readBytes(buf, n) == n;
}
static void imuPush(Evt e) { uint8_t v = e; xQueueSend(evq, &v, 0); }

static void imuTask(void *) {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  uint8_t who = 0;
  imuRead(0x00, &who, 1);
  imuWho = who;
  if (who == 0x05) {
    imuWrite(0x02, 0x60);   // CTRL1: address auto-increment, big-endian off, sensor on
    imuWrite(0x03, 0x14);   // CTRL2: accel +-4g (bits 6:4 = 001), ODR 500 Hz (0100)
    imuWrite(0x08, 0x00);
    imuWrite(0x08, 0x01);   // CTRL7: accel on, gyro off
    imuOk = true;
  }
  if (!imuOk) { vTaskDelete(nullptr); return; }

  float px = 0, py = 0, pz = 0; bool havePrev = false;
  uint32_t hits[16]; int nh = 0;          // hit times (ms) in the current window
  uint32_t lastHit = 0, lastAny = 0, cooldownUntil = 0, t0 = millis();
  int cluster = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(IMU_SAMPLE_MS));
    uint8_t d[6], st = 0;
    if (!imuRead(0x2E, &st, 1) || !(st & 1)) continue;
    if (!imuRead(0x35, d, 6)) continue;
    float x = (int16_t)(d[0] | d[1] << 8) / 8192.0f, y = (int16_t)(d[2] | d[3] << 8) / 8192.0f, z = (int16_t)(d[4] | d[5] << 8) / 8192.0f;
    uint32_t now = millis();
    float j = 0;
    if (havePrev) j = sqrtf((x - px) * (x - px) + (y - py) * (y - py) + (z - pz) * (z - pz));
    px = x; py = y; pz = z; havePrev = true;
    if (now - t0 < IMU_BOOT_IGNORE_MS || now < cooldownUntil) { cluster = 0; nh = 0; continue; }

    if (j > IMU_JERK_SPIKE_G && now - lastHit > IMU_SPIKE_GAP_MS) {
      lastHit = now;
      cluster++;
      if (j > IMU_SHAKE_JERK_G) {
        if (nh < 16) hits[nh++] = now;
      }
      int inWin = 0;
      for (int i = 0; i < nh; i++) if (now - hits[i] <= IMU_SHAKE_WINDOW_MS) inWin++;
      if (inWin >= IMU_SHAKE_HITS) { imuPush(EV_SHAKE); nh = 0; cluster = 0; cooldownUntil = now + IMU_COOLDOWN_MS; continue; }
    }
    if (j > IMU_JERK_SPIKE_G * 0.5f) lastAny = now;
    // age out old shake hits
    while (nh > 0 && now - hits[0] > IMU_SHAKE_WINDOW_MS) { for (int i = 1; i < nh; i++) hits[i - 1] = hits[i]; nh--; }
    if (cluster > 0 && now - lastAny > IMU_CLUSTER_QUIET_MS) {
      if (cluster == 1) imuPush(EV_TAP);
      else if (cluster == 2) imuPush(EV_DOUBLE_TAP);
      cluster = 0;
    }
  }
}

// ------------------------------------------------------------------ LCD
static inline void lcd_cmd(uint8_t c) {
  digitalWrite(PIN_LCD_DC, LOW);
  digitalWrite(PIN_LCD_CS, LOW);
  SPI.transfer(c);
  digitalWrite(PIN_LCD_CS, HIGH);
}
static inline void lcd_data(const uint8_t *d, size_t n) {
  digitalWrite(PIN_LCD_DC, HIGH);
  digitalWrite(PIN_LCD_CS, LOW);
  for (size_t i = 0; i < n; i++) SPI.transfer(d[i]);
  digitalWrite(PIN_LCD_CS, HIGH);
}
static inline void lcd_data8(uint8_t v) { lcd_data(&v, 1); }

static void lcd_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
  x += LCD_X_OFFSET; uint16_t x2 = x + w - 1, y1 = y + LCD_Y_OFFSET, y2 = y1 + h - 1;
  uint8_t d[4];
  lcd_cmd(0x2A); d[0] = x >> 8; d[1] = x & 0xFF; d[2] = x2 >> 8; d[3] = x2 & 0xFF; lcd_data(d, 4);
  lcd_cmd(0x2B); d[0] = y1 >> 8; d[1] = y1 & 0xFF; d[2] = y2 >> 8; d[3] = y2 & 0xFF; lcd_data(d, 4);
  lcd_cmd(0x2C);
}

static void lcd_init() {
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_SYS_EN, OUTPUT); digitalWrite(PIN_SYS_EN, HIGH);
  pinMode(PIN_LCD_CS, OUTPUT); pinMode(PIN_LCD_DC, OUTPUT);
  pinMode(PIN_LCD_RST, OUTPUT); pinMode(PIN_LCD_BL, OUTPUT);
  digitalWrite(PIN_LCD_CS, HIGH);
  analogWrite(PIN_LCD_BL, 0);

  SPI.begin(PIN_LCD_SCLK, -1, PIN_LCD_MOSI, PIN_LCD_CS);
  SPI.beginTransaction(SPISettings(LCD_SPI_HZ, MSBFIRST, SPI_MODE0));

  digitalWrite(PIN_LCD_RST, HIGH); delay(20);
  digitalWrite(PIN_LCD_RST, LOW);  delay(20);
  digitalWrite(PIN_LCD_RST, HIGH); delay(120);

  lcd_cmd(0x01); delay(150);          // SWRESET
  lcd_cmd(0x11); delay(120);          // SLPOUT
  lcd_cmd(0x3A); lcd_data8(0x55);     // 16-bit colour
  lcd_cmd(0x36); lcd_data8(LCD_MADCTL);
  lcd_cmd(0x21); delay(10);           // INVON
  lcd_cmd(0x13); delay(10);           // NORON
  lcd_cmd(0x29); delay(50);           // DISPON
}

static uint8_t pushBuf[LCD_W * 2 * 10];
static void lcd_push_frame() {
  const uint16_t *fb = cv->getBuffer();
  lcd_set_window(0, 0, LCD_W, LCD_H);
  digitalWrite(PIN_LCD_DC, HIGH);
  digitalWrite(PIN_LCD_CS, LOW);
  for (int y = 0; y < LCD_H; y += 10) {
    int rows = min(10, LCD_H - y);
    int n = rows * LCD_W;
    const uint16_t *src = fb + y * LCD_W;
    for (int i = 0; i < n; i++) {
      uint16_t v = src[i];
      pushBuf[2 * i] = v >> 8;
      pushBuf[2 * i + 1] = v & 0xFF;
    }
    SPI.writeBytes(pushBuf, n * 2);
  }
  digitalWrite(PIN_LCD_CS, HIGH);
}

// ------------------------------------------------------------------ state
enum FaceState : uint8_t { ST_IDLE, ST_THINKING, ST_WORKING, ST_WAITING, ST_DONE, ST_ERROR, ST_SLEEPING, ST_CELEBRATE, ST_COUNT };
static const char *STATE_NAMES[ST_COUNT] = {"idle", "thinking", "working", "waiting_on_you", "done", "error", "sleeping", "celebrate"};
static const char *STATE_TEXT[ST_COUNT] = {"", "Thinking", "Working", "Waiting on you", "Done", "Something went wrong", "", ""};

static FaceState state = ST_IDLE;
static uint32_t stateSince = 0, lastMsg = 0, holdMs = 0;
static int progress = -1;
static char lines[2][72];
static int nLines = 0;
static int blActive = BL_ACTIVE_DEFAULT;
static float blCur = 0;

static int parseState(const char *s) {
  for (int i = 0; i < ST_COUNT; i++) if (!strcmp(s, STATE_NAMES[i])) return i;
  if (!strcmp(s, "waiting") || !strcmp(s, "waiting_on_eric") || !strcmp(s, "attention")) return ST_WAITING;
  if (!strcmp(s, "sleep")) return ST_SLEEPING;
  if (!strcmp(s, "happy")) return ST_DONE;
  if (!strcmp(s, "nice") || !strcmp(s, "react_nice")) return ST_CELEBRATE;
  return -1;
}

// UTF-8 -> printable ASCII (GFX fonts cover 0x20..0x7E)
static void sanitize(const char *in, char *out, size_t cap) {
  size_t o = 0;
  const uint8_t *p = (const uint8_t *)in;
  while (*p && o + 1 < cap) {
    uint8_t c = *p;
    if (c == '\n') { out[o++] = '\n'; p++; continue; }
    if (c >= 0x20 && c < 0x7F) { out[o++] = c; p++; continue; }
    if (c == 0xE2 && p[1] == 0x80 && p[2]) {
      uint8_t t = p[2];
      char r = '?';
      if (t == 0x98 || t == 0x99) r = '\'';
      else if (t == 0x9C || t == 0x9D) r = '"';
      else if (t == 0x93 || t == 0x94) r = '-';
      else if (t == 0xA6) r = '.';
      out[o++] = r; p += 3; continue;
    }
    if (c >= 0xC0) {                       // other multibyte: skip whole sequence
      int len = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : 2;
      for (int k = 0; k < len && *p; k++) p++;
      out[o++] = '?';
      continue;
    }
    p++;                                   // stray control/continuation byte
  }
  out[o] = 0;
}

static int textW(const char *s) {
  int16_t x1, y1; uint16_t w, h;
  cv->getTextBounds(s, 0, 40, &x1, &y1, &w, &h);
  return w;
}

static void wrapText(const char *raw) {
  static char buf[256];
  sanitize(raw, buf, sizeof(buf));
  cv->setFont(&FreeSans9pt7b);
  cv->setTextSize(1);
  nLines = 0; lines[0][0] = lines[1][0] = 0;
  char cur[72] = "";
  const char *p = buf;
  bool truncated = false;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    if (*p == '\n') {                       // forced break
      if (nLines < 2) { strncpy(lines[nLines++], cur, 71); cur[0] = 0; }
      else { truncated = true; break; }
      p++; continue;
    }
    char word[72]; int wl = 0;
    while (*p && *p != ' ' && *p != '\n' && wl < 70) word[wl++] = *p++;
    word[wl] = 0;
    char trial[144];
    snprintf(trial, sizeof(trial), "%s%s%s", cur, cur[0] ? " " : "", word);
    if (textW(trial) <= TEXT_MAX_W && strlen(trial) < 71) { strcpy(cur, trial); continue; }
    if (cur[0]) {
      if (nLines >= 1) { truncated = true; break; }
      strncpy(lines[nLines++], cur, 71);
    }
    strncpy(cur, word, 71); cur[71] = 0;
    while (textW(cur) > TEXT_MAX_W && strlen(cur) > 1) cur[strlen(cur) - 1] = 0;
  }
  if (cur[0] && nLines < 2) { strncpy(lines[nLines++], cur, 71); }
  else if (cur[0]) truncated = true;
  if (truncated && nLines > 0) {
    char *l = lines[nLines - 1];
    char t[80];
    snprintf(t, sizeof(t), "%s...", l);
    while (textW(t) > TEXT_MAX_W && strlen(l) > 0) { l[strlen(l) - 1] = 0; snprintf(t, sizeof(t), "%s...", l); }
    strncpy(l, t, 71);
  }
  for (int i = 0; i < 2; i++) lines[i][71] = 0;
}

static uint32_t defaultHold(FaceState s) {
  switch (s) {
    case ST_IDLE: case ST_SLEEPING: return 0;
    case ST_DONE: return DONE_HOLD_MS;
    case ST_WAITING: return WAITING_HOLD_MS;
    case ST_CELEBRATE: return DONE_HOLD_MS;
    default: return ACTIVE_HOLD_MS;
  }
}

static void setState(FaceState s, const char *text, int prog, uint32_t ttlMs) {
  state = s;
  stateSince = millis();
  wrapText(text ? text : STATE_TEXT[s]);
  progress = prog;
  holdMs = ttlMs ? ttlMs : defaultHold(s);
}

static void checkTimeouts(uint32_t now) {
  if (holdMs && state != ST_IDLE && state != ST_SLEEPING && now - stateSince > holdMs) {
    setState(ST_IDLE, nullptr, -1, 0);
  } else if (state == ST_IDLE && now - stateSince > SLEEP_AFTER_MS) {
    setState(ST_SLEEPING, nullptr, -1, 0);
  }
}

// ------------------------------------------------------------------ serial
static void reply(JsonDocument &d) { serializeJson(d, Serial); Serial.print('\n'); }
static void replyErr(const char *err) {
  JsonDocument d; d["ok"] = false; d["err"] = err; reply(d);
}
static void replyStatus(const char *ackName) {
  JsonDocument d;
  d["ok"] = true;
  d["ack"] = ackName;
  d["state"] = STATE_NAMES[state];
  if (progress >= 0) d["progress"] = progress;
  d["uptime_s"] = millis() / 1000;
  d["imu"] = imuOk;
  d["imu_who"] = (int)imuWho;
  d["v"] = FW_VERSION;
  reply(d);
}

static void handleLine(char *line) {
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, line);
  if (e) { replyErr("bad_json"); return; }
  if (!doc.is<JsonObject>()) { replyErr("not_object"); return; }

  const char *cmd = doc["cmd"] | (const char *)nullptr;
  if (cmd) {
    if (!strcmp(cmd, "ping")) { replyStatus("pong"); return; }
    if (!strcmp(cmd, "brightness")) {
      blActive = constrain((int)(doc["value"] | 255), 0, 255);
      replyStatus("brightness"); return;
    }
    replyErr("unknown_cmd"); return;
  }

  const char *st = doc["state"] | (const char *)nullptr;
  if (!st) { replyErr("missing_state"); return; }
  int s = parseState(st);
  if (s < 0) { replyErr("unknown_state"); return; }

  const char *text = doc["text"].is<const char *>() ? doc["text"].as<const char *>() : nullptr;
  int prog = -1;
  if (!doc["progress"].isNull() && doc["progress"].is<float>()) prog = constrain((int)doc["progress"].as<float>(), 0, 100);
  uint32_t ttl = (uint32_t)(doc["ttl"] | 0) * 1000UL;

  lastMsg = millis();
  setState((FaceState)s, text, prog, ttl);
  JsonDocument d;
  d["ok"] = true;
  d["ack"] = STATE_NAMES[s];
  if (prog >= 0) d["progress"] = prog;
  reply(d);
}

static char rx[RX_MAX];
static size_t rxLen = 0;
static bool rxOverflow = false;
static void pollSerial() {
  while (Serial.available()) {
    int c = Serial.read();
    if (c < 0) break;
    if (c == '\n' || c == '\r') {
      if (rxOverflow) { replyErr("line_too_long"); rxOverflow = false; rxLen = 0; continue; }
      if (rxLen) { rx[rxLen] = 0; handleLine(rx); rxLen = 0; }
    } else if (rxLen < RX_MAX - 1) {
      rx[rxLen++] = (char)c;
    } else {
      rxOverflow = true;
    }
  }
}

// ------------------------------------------------------------------ drawing
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static uint16_t mix565(uint16_t a, uint16_t b, float t) {
  t = constrain(t, 0.0f, 1.0f);
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return ((int)lerpf(ar, br, t) << 11) | ((int)lerpf(ag, bg, t) << 5) | (int)lerpf(ab, bb, t);
}

static void thickLine(float x0, float y0, float x1, float y1, int th, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0;
  int n = max(1, (int)(sqrtf(dx * dx + dy * dy) / 1.5f));
  for (int i = 0; i <= n; i++) {
    float t = (float)i / n;
    cv->fillCircle(lroundf(x0 + dx * t), lroundf(y0 + dy * t), th / 2, c);
  }
}

// angles in degrees, 0 = right, 90 = down (screen coords)
static void thickArc(float cx, float cy, float r, float a0, float a1, int th, uint16_t c) {
  float r0 = a0 * DEG_TO_RAD, r1 = a1 * DEG_TO_RAD;
  int n = max(6, (int)(fabsf(r1 - r0) * r / 1.5f));
  for (int i = 0; i <= n; i++) {
    float a = r0 + (r1 - r0) * i / n;
    cv->fillCircle(lroundf(cx + r * cosf(a)), lroundf(cy + r * sinf(a)), th / 2, c);
  }
}

static void pill(float cx, float cy, float w, float h, uint16_t c) {
  int iw = max(2, (int)lroundf(w)), ih = max(3, (int)lroundf(h));
  int r = (min(iw, ih) / 2) * EYE_ROUNDNESS / 100;
  cv->fillRoundRect(lroundf(cx - iw / 2.0f), lroundf(cy - ih / 2.0f), iw, ih, r, c);
}

enum EyeKind { EK_PILL, EK_HAPPY, EK_CLOSED, EK_X, EK_SPIRAL };
enum MouthKind { MK_NONE, MK_SMALL, MK_BIG, MK_FLAT, MK_O, MK_WAVY, MK_SMIRK, MK_PUCKER };
struct Pose { float dx, dy, ws, hs; };
static Pose cur = {0, 0, 1, 1};

static uint32_t nextBlink = 3000, blinkStart = 0;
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

enum Reaction : uint8_t { RX_NONE, RX_POKE, RX_WAKE, RX_DIZZY };
static Reaction rxKind = RX_NONE;
static uint32_t rxStart = 0;
static void startReaction(Reaction r) { rxKind = r; rxStart = millis(); }

static void emitEvent(const char *name, int extra = -1) {
  JsonDocument d; d["event"] = name;
  if (extra >= 0) d["brightness"] = extra;
  reply(d);
}

static void render(uint32_t now) {
  float g = now / 1000.0f;
  float st = (now - stateSince) / 1000.0f;
  float breath = sinf(g * TWO_PI / BREATH_PERIOD_S);
  float bob = breath * BREATH_AMP_PX;

  Pose tgt = {0, 0, 1, 1};
  float celTilt = 0, celHL = 1, celHR = 1;
  bool celeb = false;
  EyeKind ek = EK_PILL;
  MouthKind mk = MK_SMALL;
  bool doBlink = true;

  switch (state) {
    case ST_IDLE: break;
    case ST_THINKING:
      tgt = {9 + 3 * sinf(g * 0.7f), -9, 0.95f, 0.85f}; mk = MK_FLAT; break;
    case ST_WORKING:
      tgt = {10 * sinf(g * 1.3f), 3, 1.0f, 0.62f}; mk = MK_FLAT; break;
    case ST_WAITING:
      tgt = {0, -3, 1.08f, 1.18f}; mk = MK_O;
      bob -= fabsf(sinf(g * PI / 1.4f)) * 4; break;
    case ST_DONE:
    case ST_CELEBRATE:
      ek = EK_HAPPY; mk = MK_BIG; doBlink = false;
      if (st < CELEB_S) {
        // Smug "nice" beat (from the reference GIF): smirk, pucker, release into a slow smug smile with a head tilt.
        static const float KT[5] = {0, 0.4f, 1.0f, 1.5f, CELEB_S};
        static const float K_TILT[5] = {-3, 0, 5, 4, 0};
        static const float K_HL[5] = {0.6f, 0.40f, 0.45f, 0.5f, 0.5f};
        static const float K_HR[5] = {0.78f, 0.40f, 0.45f, 0.5f, 0.5f};
        static const float K_DX[5] = {-3, 0, 3, 4, 0};
        static const float K_POP[5] = {0, -3, 0, 0, 0};
        int k = 0; while (k < 3 && st >= KT[k + 1]) k++;
        float u = (st - KT[k]) / (KT[k + 1] - KT[k]); u = u * u * (3 - 2 * u);
        celTilt = lerpf(K_TILT[k], K_TILT[k + 1], u);
        celHL = lerpf(K_HL[k], K_HL[k + 1], u);
        celHR = lerpf(K_HR[k], K_HR[k + 1], u);
        tgt = {lerpf(K_DX[k], K_DX[k + 1], u), (k == 1) ? -2.0f : 0.0f, k == 1 ? 1.1f : 1.0f, 1};
        bob += lerpf(K_POP[k], K_POP[k + 1], u);
        ek = EK_PILL; celeb = true;
        mk = (st < KT[1]) ? MK_SMIRK : (st < KT[2]) ? MK_PUCKER : MK_BIG;
      } else {
        bob -= fabsf(sinf(g * PI * 1.2f)) * 2;
      }
      break;
    case ST_ERROR:
      ek = EK_X; mk = MK_WAVY; doBlink = false;
      tgt.dx = st < 1.2f ? 6 * sinf(st * 30) * (1.2f - st) : 0; break;
    case ST_SLEEPING:
      ek = EK_CLOSED; mk = MK_NONE; doBlink = false;
      bob = breath * BREATH_AMP_PX * 1.6f; break;
    default: break;
  }
  // short overlay reactions (poke, wake, dizzy) on top of whatever state is showing
  float rt = (now - rxStart) / 1000.0f;
  if (rxKind == RX_POKE) {
    if (rt < POKE_S) { ek = EK_HAPPY; mk = MK_BIG; doBlink = false; bob -= fabsf(sinf(rt * PI / (POKE_S / 2))) * 8; }
    else rxKind = RX_NONE;
  } else if (rxKind == RX_WAKE) {
    if (rt < WAKE_S) { ek = EK_PILL; mk = MK_SMALL; doBlink = false; tgt = {0, -2, 1.12f, 1.18f}; bob -= sinf(rt / WAKE_S * PI) * 5; }
    else rxKind = RX_NONE;
  } else if (rxKind == RX_DIZZY) {
    if (rt < DIZZY_S) { ek = EK_SPIRAL; mk = MK_WAVY; doBlink = false; tgt = {0, 0, 1, 1}; bob += sinf(rt * 14) * 2.5f * (1 - rt / DIZZY_S); celeb = false; }
    else rxKind = RX_NONE;
  }
  cur.dx = (state == ST_ERROR) ? tgt.dx : lerpf(cur.dx, tgt.dx, EASE);
  cur.dy = lerpf(cur.dy, tgt.dy, EASE);
  cur.ws = lerpf(cur.ws, tgt.ws, EASE);
  cur.hs = lerpf(cur.hs, tgt.hs, EASE);
  float blink = doBlink ? blinkFactor(now) : 1.0f;

  cv->fillScreen(COL_BG);

  // Layout: compact (text/progress present) or full-screen (no text, no bar). Eased between the two.
  const bool wantFull = (nLines == 0 && progress < 0);
  static float lt = 0;                       // 0 = compact, 1 = full
  lt = lerpf(lt, wantFull ? 1.0f : 0.0f, 0.2f);
  if (fabsf(lt - (wantFull ? 1.0f : 0.0f)) < 0.01f) lt = wantFull ? 1.0f : 0.0f;
  const float S = lerpf(1.0f, FULL_SCALE, lt);
  const float cx = SCREEN_CX;
  const float eyeCY = lerpf(EYE_CY, FULL_EYE_CY, lt);
  const float mouthCY = lerpf(MOUTH_CY, FULL_MOUTH_CY, lt);
  const float eSpace = EYE_SPACING * S, eW = EYE_W * S, eH = EYE_H * S, eLine = EYE_LINE_W * S;
  const int mLine = max(2, (int)lroundf(MOUTH_LINE_W * S));

#if PLATE_ENABLED
  int pX = lroundf(lerpf(PLATE_X, FULL_PLATE_X, lt)), pW = lroundf(lerpf(PLATE_W, FULL_PLATE_W, lt));
  int pH = lroundf(lerpf(PLATE_H, FULL_PLATE_H, lt)), pR = lroundf(lerpf(PLATE_R, FULL_PLATE_R, lt));
  int py = lroundf(lerpf(PLATE_Y, FULL_PLATE_Y, lt)) + (int)lroundf(bob * 0.4f);
  cv->fillRoundRect(pX, py, pW, pH, pR, COL_PLATE);
  if (state == ST_WAITING) {
    uint16_t edge = mix565(COL_PLATE, COL_ACCENT, 0.5f + 0.5f * sinf(g * TWO_PI / 1.6f));
    cv->drawRoundRect(pX, py, pW, pH, pR, edge);
    cv->drawRoundRect(pX + 1, py + 1, pW - 2, pH - 2, pR - 1, edge);
  }
#endif

  bob *= S;
  float ey = eyeCY + cur.dy * S + bob;
  float ex[2] = {cx - eSpace / 2.0f + cur.dx * S, cx + eSpace / 2.0f + cur.dx * S};
  for (int i = 0; i < 2; i++) {
    float x = ex[i];
    float yy = ey + (celeb ? (i ? 1 : -1) * celTilt * 0.5f * S : 0);   // head tilt: one eye higher
    switch (ek) {
      case EK_PILL: pill(x, yy + (celeb ? eH * 0.12f : 0), eW * cur.ws, eH * (celeb ? (i ? celHR : celHL) : cur.hs * blink), COL_FG); break;
      case EK_HAPPY: thickArc(x, ey + eH * 0.25f, eW * 0.75f, 200, 340, eLine, COL_FG); break;
      case EK_CLOSED: thickArc(x, ey - eH * 0.15f, eW * 0.7f, 25, 155, eLine - 2, COL_DIM); break;
      case EK_SPIRAL: {
        float wob = sinf(rt * 14 + i) * 3 * S * (1 - rt / DIZZY_S);
        for (int k = 0; k < 40; k++) {
          float f = k / 39.0f, a = f * TWO_PI * 2.2f + rt * 9.0f * (i ? -1 : 1);
          cv->fillCircle(lroundf(x + wob + f * eW * 0.62f * cosf(a)), lroundf(yy + f * eW * 0.62f * sinf(a)), max(1, (int)lroundf(1.6f * S)), COL_FG);
        }
      } break;
      case EK_X: {
        float sx = eW * 0.5f;
        thickLine(x - sx, ey - sx, x + sx, ey + sx, eLine - 1, COL_FG);
        thickLine(x - sx, ey + sx, x + sx, ey - sx, eLine - 1, COL_FG);
      } break;
    }
  }

  float mx = cx + cur.dx * S * 0.5f, my = mouthCY + bob + cur.dy * S * 0.4f + (celeb ? celTilt * 0.4f * S : 0);
  switch (mk) {
    case MK_SMALL: thickArc(mx, my - 12 * S, 14 * S, 40, 140, mLine, COL_DIM); break;
    case MK_BIG: thickArc(mx, my - 16 * S, 20 * S, 25, 155, mLine + 1, COL_ACCENT); break;
    case MK_FLAT: cv->fillRoundRect(lroundf(mx - 11 * S), lroundf(my - 2 * S), lroundf(22 * S), mLine, mLine / 2, COL_DIM); break;
    case MK_O: cv->fillCircle(lroundf(mx), lroundf(my), lroundf(6 * S), COL_DIM); cv->fillCircle(lroundf(mx), lroundf(my), lroundf(3 * S), COL_FACEBG); break;
    case MK_SMIRK: for (int i = 0; i <= 16; i++) { float uu = i / 8.0f - 1; cv->fillCircle(lroundf(mx + uu * 14 * S), lroundf(my - 6 * S - 4 * S * uu + 3 * S * uu * uu), max(1, mLine / 2), COL_DIM); } break;
    case MK_PUCKER: cv->fillRoundRect(lroundf(mx - 5 * S), lroundf(my - 4 * S), lroundf(10 * S), lroundf(8 * S), lroundf(3.5f * S), COL_DIM); break;
    case MK_WAVY: for (int x = -14; x <= 14; x++) cv->fillCircle(lroundf(mx + x * S), lroundf(my + 3 * S * sinf(x * 0.45f)), max(1, mLine / 2), COL_DIM); break;
    default: break;
  }

  // state extras (kept sparse on purpose)
  if (state == ST_THINKING) {
    const int dx[3] = {30, 42, 54}, dy[3] = {-6, -19, -34}, dr[3] = {3, 4, 6};
    for (int i = 0; i < 3; i++) {
      float a = 0.5f + 0.5f * sinf(g * 3.0f - i * 0.9f);
      cv->fillCircle(lroundf(cx + dx[i] * S), lroundf(eyeCY + dy[i] * S + bob * 0.4f), lroundf(dr[i] * S), mix565(COL_FACEBG, COL_ACCENT, 0.25f + 0.75f * a));
    }
  } else if (state == ST_WORKING) {
    int y = lroundf(mouthCY + 22 * S + bob * 0.4f);
    int x = lroundf(cx + 40 * S * sinf(g * 2.2f));
    cv->fillRoundRect(x - lroundf(13 * S), y, lroundf(26 * S), lroundf(4 * S), lroundf(2 * S), COL_ACCENT);
  } else if (state == ST_SLEEPING) {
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

  // status text
  cv->setFont(&FreeSans9pt7b);
  cv->setTextSize(1);
  cv->setTextColor(state == ST_SLEEPING ? COL_DIM : COL_TEXT);
  for (int i = 0; i < nLines; i++) {
    int w = textW(lines[i]);
    int y = (nLines == 1) ? TEXT_Y_SINGLE : (i == 0 ? TEXT_Y1 : TEXT_Y2);
    cv->setCursor(SCREEN_CX - w / 2, y);
    cv->print(lines[i]);
  }

  if (progress >= 0) {
    cv->fillRoundRect(PROG_X, PROG_Y, PROG_W, PROG_H, PROG_H / 2, COL_TRACK);
    int w = PROG_W * progress / 100;
    if (w > 0) cv->fillRoundRect(PROG_X, PROG_Y, max(w, PROG_H), PROG_H, PROG_H / 2, COL_ACCENT);
  }
}

// ------------------------------------------------------------------ main
void setup() {
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);
  lcd_init();
  pinMode(PIN_BTN_BOOT, INPUT_PULLUP);
  evq = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreatePinnedToCore(imuTask, "imu", 4096, nullptr, 2, nullptr, 0);
  cv = new GFXcanvas16(LCD_W, LCD_H);
  if (!cv || !cv->getBuffer()) {
    analogWrite(PIN_LCD_BL, 255);
    while (true) { Serial.println("{\"ok\":false,\"err\":\"no_framebuffer\"}"); delay(2000); }
  }
  cv->setTextWrap(false);
  randomSeed(esp_random());
  setState(ST_IDLE, nullptr, -1, 0);
  render(millis());
  lcd_push_frame();
  delay(200);
  delay(300);
  Serial.printf("{\"hello\":\"grokface\",\"v\":\"%s\",\"w\":%d,\"h\":%d,\"imu\":%s,\"imu_who\":%d}\n", FW_VERSION, LCD_W, LCD_H, imuOk ? "true" : "false", (int)imuWho);
}

static void wakeIfResting() {
  if (state == ST_SLEEPING || state == ST_IDLE) setState(ST_IDLE, nullptr, -1, 0);
}

static void pollInputs(uint32_t now) {
  // BOOT button: short press = poke, hold = cycle brightness
  static bool down = false, longDone = false; static uint32_t downAt = 0;
  bool pressed = digitalRead(PIN_BTN_BOOT) == LOW;
  if (pressed && !down && now - downAt > BTN_DEBOUNCE_MS) { down = true; longDone = false; downAt = now; }
  else if (down && pressed && !longDone && now - downAt >= BTN_LONG_MS) {
    longDone = true;
    int idx = 0;
    for (size_t i = 0; i < sizeof(BRIGHTNESS_STEPS) / sizeof(int); i++) if (BRIGHTNESS_STEPS[i] <= blActive) { idx = i; break; }
    blActive = BRIGHTNESS_STEPS[(idx + 1) % (sizeof(BRIGHTNESS_STEPS) / sizeof(int))];
    emitEvent("boot_long", blActive);
  } else if (down && !pressed && now - downAt > BTN_DEBOUNCE_MS) {
    down = false; downAt = now;
    if (!longDone) { wakeIfResting(); startReaction(RX_POKE); emitEvent("boot_short"); }
  }

  uint8_t e;
  while (evq && xQueueReceive(evq, &e, 0) == pdTRUE) {
    if (e == EV_TAP) {
      if (state == ST_SLEEPING || state == ST_IDLE) { wakeIfResting(); startReaction(RX_WAKE); }
      emitEvent("tap");
    } else if (e == EV_DOUBLE_TAP) {
      setState(ST_CELEBRATE, nullptr, -1, 0);     // feed: reuse the celebrate motion
      emitEvent("double_tap");
    } else if (e == EV_SHAKE) {
      wakeIfResting(); startReaction(RX_DIZZY);
      emitEvent("shake");
    }
  }
}

void loop() {
  static uint32_t lastFrame = 0;
  uint32_t now = millis();
  pollSerial();
  pollInputs(now);
  checkTimeouts(now);

  float blTarget = (state == ST_SLEEPING) ? min(BL_SLEEP, blActive) : blActive;
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    blCur = lerpf(blCur, blTarget, 0.08f);
    if (fabsf(blCur - blTarget) < 1) blCur = blTarget;
    analogWrite(PIN_LCD_BL, (int)blCur);
    render(now);
    lcd_push_frame();
  } else {
    delay(1);
  }
}
