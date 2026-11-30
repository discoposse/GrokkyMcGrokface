// grokface firmware: animated status face for Grok Bot.
// Protocol: newline-delimited JSON over USB CDC (115200).
//   {"state":"working","text":"Drafting the brief","progress":40,"ttl":120}
//   {"cmd":"ping"}   {"cmd":"brightness","value":180}
// Reply: one JSON line, e.g. {"ok":true,"ack":"working","progress":40}

#include <Arduino.h>
#include <SPI.h>
#include <math.h>
#include <Adafruit_GFX.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include "board_pins.h"
#include "config.h"
#include "face_style.h"
#include "face_render.h"

#define FW_VERSION "0.2.0"

GFXcanvas16 *cv = nullptr;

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

// Push only the 10-row bands that changed since the last frame. The canvas is
// an off-screen sprite, so the panel never shows a half-drawn frame.
#define BAND_ROWS 10
#define N_BANDS ((LCD_H + BAND_ROWS - 1) / BAND_ROWS)
static uint8_t pushBuf[LCD_W * 2 * BAND_ROWS];
static uint32_t bandHash[N_BANDS];
static bool bandValid = false;
static uint32_t framesPushed = 0, bandsPushed = 0;
static uint32_t hashBand(const uint16_t *p, int n) {
  uint32_t h = 2166136261u;
  const uint32_t *q = (const uint32_t *)p;
  for (int i = 0; i < n / 2; i++) { h ^= q[i]; h *= 16777619u; }
  return h;
}
static void lcd_push_frame() {
  const uint16_t *fb = cv->getBuffer();
  for (int b = 0; b < N_BANDS; b++) {
    int y = b * BAND_ROWS, rows = min(BAND_ROWS, LCD_H - y), n = rows * LCD_W;
    const uint16_t *src = fb + y * LCD_W;
    uint32_t h = hashBand(src, n);
    if (bandValid && h == bandHash[b]) continue;
    bandHash[b] = h; bandsPushed++;
    lcd_set_window(0, y, LCD_W, rows);
    digitalWrite(PIN_LCD_DC, HIGH);
    digitalWrite(PIN_LCD_CS, LOW);
    for (int i = 0; i < n; i++) { uint16_t v = src[i]; pushBuf[2 * i] = v >> 8; pushBuf[2 * i + 1] = v & 0xFF; }
    SPI.writeBytes(pushBuf, n * 2);
    digitalWrite(PIN_LCD_CS, HIGH);
  }
  bandValid = true; framesPushed++;
}


// ------------------------------------------------------------------ state
static FaceState state = ST_IDLE;
static uint32_t stateSince = 0, lastMsg = 0, holdMs = 0;
static Motion motion = MO_NONE; static uint32_t motionStart = 0;
static ExitMotion exitMotion = EX_NONE;
static bool exiting = false; static FaceState exitState = ST_IDLE; static uint32_t exitStateSince = 0, exitStart = 0;
static int progress = -1;
static char lines[2][72];
static int nLines = 0;
static int blActive = BL_ACTIVE_DEFAULT;
static float blCur = 0;
static Reaction rxKind = RX_NONE;
static uint32_t rxStart = 0;
static void startReaction(Reaction r) { rxKind = r; rxStart = millis(); }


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

static void startMotion(Motion m) { motion = m; motionStart = millis(); }

// mo / ex = MO_AUTO / EX_AUTO picks the state's default
static void setState(FaceState s, const char *text, int prog, uint32_t ttlMs, Motion mo = MO_AUTO, ExitMotion ex = EX_AUTO) {
  uint32_t now = millis();
  bool changed = (s != state);
  // the leaving face slides out first if its exit motion says so
  if (changed && exitMotion == EX_SLIDEOUT) {
    exiting = true; exitState = state; exitStateSince = stateSince; exitStart = now;
  }
  stateSince = now;                            // any message refreshes the hold timer
  state = s;
  wrapText(text ? text : STATE_TEXT[s]);
  progress = prog;
  holdMs = ttlMs ? ttlMs : defaultHold(s);
  exitMotion = (ex == EX_AUTO) ? defaultExit(s) : ex;
  Motion m = (mo == MO_AUTO) ? defaultMotion(s) : mo;
  if (exiting && m == MO_NONE) m = MO_SLIDE;   // come back in after a slide-out
  if (changed || mo != MO_AUTO) {
    motion = m;
    motionStart = exiting ? exitStart + (uint32_t)(SLIDEOUT_S * 1000) : now;
  }
}

static void checkTimeouts(uint32_t now) {
  if (exiting && now - exitStart > (uint32_t)(SLIDEOUT_S * 1000)) exiting = false;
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

  int mo = MO_AUTO, ex = EX_AUTO;
  const char *ms = doc["motion"] | (const char *)nullptr;
  if (ms) { mo = parseMotion(ms); if (mo < 0) { replyErr("unknown_motion"); return; } }
  const char *xs = doc["exit"] | (const char *)nullptr;
  if (xs) { ex = parseExit(xs); if (ex < 0) { replyErr("unknown_exit"); return; } }

  const char *st = doc["state"] | (const char *)nullptr;
  if (!st) {
    // {"motion":"shake"} on its own plays a motion on the current face
    if (ms) {
      startMotion(mo == MO_AUTO ? defaultMotion(state) : (Motion)mo); if (xs) exitMotion = (ExitMotion)ex;
      lastMsg = millis();
      JsonDocument d; d["ok"] = true; d["ack"] = "motion"; d["motion"] = MOTION_NAMES[motion]; reply(d); return;
    }
    replyErr("missing_state"); return;
  }
  int s = parseState(st);
  if (s < 0) { replyErr("unknown_state"); return; }

  const char *text = doc["text"].is<const char *>() ? doc["text"].as<const char *>() : nullptr;
  int prog = -1;
  if (!doc["progress"].isNull() && doc["progress"].is<float>()) prog = constrain((int)doc["progress"].as<float>(), 0, 100);
  uint32_t ttl = (uint32_t)(doc["ttl"] | 0) * 1000UL;

  lastMsg = millis();
  setState((FaceState)s, text, prog, ttl, (Motion)mo, (ExitMotion)ex);
  JsonDocument d;
  d["ok"] = true;
  d["ack"] = STATE_NAMES[s];
  if (prog >= 0) d["progress"] = prog;
  if (motion != MO_NONE) d["motion"] = MOTION_NAMES[motion];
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

static void emitEvent(const char *name, int extra = -1) {
  JsonDocument d; d["event"] = name;
  if (extra >= 0) d["brightness"] = extra;
  reply(d);
}


static void render(uint32_t now) {
  RenderIn in;
  in.now = now; in.state = state; in.stateSince = stateSince;
  in.motion = motion; in.motionStart = motionStart;
  in.exiting = exiting; in.exitState = exitState; in.exitStateSince = exitStateSince; in.exitStart = exitStart;
  in.nLines = nLines; in.lines = lines; in.progress = progress;
  in.rxKind = rxKind; in.rxStart = rxStart;
  renderFace(in);
  float rt = (now - rxStart) / 1000.0f;
  if ((rxKind == RX_POKE && rt >= POKE_S) || (rxKind == RX_WAKE && rt >= WAKE_S) || (rxKind == RX_DIZZY && rt >= DIZZY_S)) rxKind = RX_NONE;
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
