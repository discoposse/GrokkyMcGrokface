// grokface firmware: animated status face for Grok Bot.
// Protocol: newline-delimited JSON over USB CDC (115200), or the same JSON over Wi-Fi (POST /cmd).
//   {"state":"working","text":"Drafting the brief","progress":40,"ttl":120}
//   {"cmd":"ping"}   {"cmd":"brightness","value":180}
//   {"cmd":"wifi_status"}   {"cmd":"wifi_scan"}                       (USB or Wi-Fi)
//   {"cmd":"wifi_set","ssid":"Home","pass":"...","host":"grokface","token":""}   (USB only)
//   {"cmd":"wifi_forget"}                                             (USB only)
//   {"cmd":"buzz","pattern":"double"}   {"cmd":"buzz","hz":2700,"ms":150}   {"cmd":"buzz","pattern":"stop"}
//   {"cmd":"buzz_config","volume":40,"haptic":true}                   (saved on the board)
//   {"state":"waiting_on_you","text":"...","buzz":"double"}           (a face and a buzz together)
// Reply: one JSON line, e.g. {"ok":true,"ack":"working","progress":40}

#include <Arduino.h>
#include <SPI.h>
#include <math.h>
#include <Adafruit_GFX.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include "board_pins.h"
#include "config.h"
#ifdef BUZZ_DEBUG
#include "soc/gpio_struct.h"
#endif
#include "face_style.h"
#include "face_render.h"
#include "timing.h"
#include "web_page.h"
#include "buzz_patterns.h"

#ifdef GROKFACE_BEEP_DIAG
#define FW_VERSION "0.3.4-diag"
#else
#define FW_VERSION "0.3.4"
#endif

GFXcanvas16 *cv = nullptr;

// ------------------------------------------------------------------ events (IMU + BOOT button)
enum Evt : uint8_t { EV_NONE, EV_TAP, EV_DOUBLE_TAP, EV_SHAKE };
static QueueHandle_t evq = nullptr;
static volatile uint8_t imuWho = 0;     // WHO_AM_I readback (expect 0x05)
static volatile bool imuOk = false;
static volatile uint32_t imuTries = 0;     // WHO_AM_I attempts so far, shown in ping
static volatile uint32_t imuMuteUntil = 0;  // set while the buzzer or motor plays, so its own shaking is not read as a tap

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

// A reset in the middle of a sensor read (flashing does this, the old firmware reads at 500 Hz) can leave
// the QMI8658 part way through a byte. Clock SCL until the sensor lets go of SDA, then send a STOP.
static void i2cBusRecover() {
  pinMode(PIN_I2C_SDA, INPUT_PULLUP);
  pinMode(PIN_I2C_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_I2C_SCL, HIGH); delayMicroseconds(5);
  for (int i = 0; i < 9; i++) {
    digitalWrite(PIN_I2C_SCL, LOW); delayMicroseconds(5);
    digitalWrite(PIN_I2C_SCL, HIGH); delayMicroseconds(5);
  }
  pinMode(PIN_I2C_SDA, OUTPUT_OPEN_DRAIN);
  digitalWrite(PIN_I2C_SDA, LOW); delayMicroseconds(5);
  digitalWrite(PIN_I2C_SDA, HIGH); delayMicroseconds(5);   // SDA rising while SCL is high = STOP
  pinMode(PIN_I2C_SDA, INPUT); pinMode(PIN_I2C_SCL, INPUT);
}

static bool imuInit() {
  uint8_t who = 0;
  imuRead(0x00, &who, 1);
  if (who != 0x05) {                              // no answer: soft reset the sensor and ask again
    imuWrite(0x60, 0xB0);
    vTaskDelay(pdMS_TO_TICKS(20));
    who = 0; imuRead(0x00, &who, 1);
  }
  imuWho = who;
  if (who != 0x05) return false;
  imuWrite(0x02, 0x60);   // CTRL1: address auto-increment, big-endian off, sensor on
  imuWrite(0x03, 0x14);   // CTRL2: accel +-4g (bits 6:4 = 001), ODR 500 Hz (0100)
  imuWrite(0x08, 0x00);
  imuWrite(0x08, 0x01);   // CTRL7: accel on, gyro off
  return true;
}

static void imuTask(void *) {
  // 0.3.2 and older read WHO_AM_I once and gave up for good when it failed, which happened after a flash.
  // Now the bus is cleared first, and the sensor is asked again until it answers.
  i2cBusRecover();
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  for (uint32_t attempt = 1;; attempt++) {
    imuTries = attempt;
    if (imuInit()) break;
    if (attempt % 5 == 0) { Wire.end(); i2cBusRecover(); Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000); }
    vTaskDelay(pdMS_TO_TICKS(attempt < 10 ? IMU_RETRY_FAST_MS : IMU_RETRY_SLOW_MS));
  }
  imuOk = true;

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
    if (now - t0 < IMU_BOOT_IGNORE_MS || now < cooldownUntil || (int32_t)(imuMuteUntil - now) > 0) { cluster = 0; nh = 0; continue; }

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
  if (exiting && elapsedOver(now, exitStart, (uint32_t)(SLIDEOUT_S * 1000))) exiting = false;
  if (holdMs && state != ST_IDLE && state != ST_SLEEPING && elapsedOver(now, stateSince, holdMs)) {
    setState(ST_IDLE, nullptr, -1, 0);
  } else if (state == ST_IDLE && elapsedOver(now, stateSince, SLEEP_AFTER_MS)) {
    setState(ST_SLEEPING, nullptr, -1, 0);
  }
}

// ------------------------------------------------------------------ serial
// Replies go to USB, or into a string when the command came in over Wi-Fi.
#ifdef GROKFACE_BEEP_DIAG
static bool diagPending = false;               // set by {"cmd":"beep_diag"}, run from loop()
#endif
static String *replyCapture = nullptr;
static bool fromNet = false;
static void reply(JsonDocument &d) {
  if (replyCapture) { replyCapture->clear(); serializeJson(d, *replyCapture); replyCapture->concat('\n'); return; }
  serializeJson(d, Serial); Serial.print('\n');
}
static void wifiFill(JsonObject w);
// The text on screen right now, as wrapped (two lines joined with a space), or nothing.
static void addText(JsonDocument &d) {
  if (!nLines) return;
  char t[150]; snprintf(t, sizeof(t), "%s%s%s", lines[0], nLines > 1 ? " " : "", nLines > 1 ? lines[1] : "");
  d["text"] = t;
}
static bool wifiCommand(const char *cmd, JsonDocument &doc);
static bool buzzCommand(const char *cmd, JsonDocument &doc);
static void buzzFill(JsonObject b);
static int buzzForMessage(JsonDocument &doc);
static void buzzPattern(int i);
static void replyErr(const char *err) {
  JsonDocument d; d["ok"] = false; d["err"] = err; reply(d);
}
static void replyStatus(const char *ackName) {
  JsonDocument d;
  d["ok"] = true;
  d["ack"] = ackName;
  d["state"] = STATE_NAMES[state];
  addText(d);
  if (progress >= 0) d["progress"] = progress;
  d["uptime_s"] = millis() / 1000;
  d["imu"] = imuOk;
  d["imu_who"] = (int)imuWho;
  d["imu_tries"] = (uint32_t)imuTries;
  d["v"] = FW_VERSION;
  buzzFill(d["buzz"].to<JsonObject>());
  wifiFill(d["wifi"].to<JsonObject>());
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
#ifdef GROKFACE_BEEP_DIAG
    if (!strcmp(cmd, "beep_diag")) { diagPending = true; JsonDocument d; d["ok"] = true; d["ack"] = "beep_diag"; d["note"] = "runs in about 9 s"; reply(d); return; }
#endif
    if (wifiCommand(cmd, doc)) return;
    if (buzzCommand(cmd, doc)) return;
    replyErr("unknown_cmd"); return;
  }

  int mo = MO_AUTO, ex = EX_AUTO;
  const char *ms = doc["motion"] | (const char *)nullptr;
  if (ms) { mo = parseMotion(ms); if (mo < 0) { replyErr("unknown_motion"); return; } }
  const char *xs = doc["exit"] | (const char *)nullptr;
  if (xs) { ex = parseExit(xs); if (ex < 0) { replyErr("unknown_exit"); return; } }

  int bz = buzzForMessage(doc);                 // optional "buzz":"double" next to a face or a motion
  if (bz == -2) { replyErr("unknown_buzz"); return; }

  const char *st = doc["state"] | (const char *)nullptr;
  if (!st) {
    // {"motion":"shake"} on its own plays a motion on the current face
    if (ms) {
      startMotion(mo == MO_AUTO ? defaultMotion(state) : (Motion)mo); if (xs) exitMotion = (ExitMotion)ex;
      lastMsg = millis();
      buzzPattern(bz);
      JsonDocument d; d["ok"] = true; d["ack"] = "motion"; d["motion"] = MOTION_NAMES[motion];
      if (bz >= 0) d["buzz"] = BUZZ_PATTERNS[bz].name;
      reply(d); return;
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
  buzzPattern(bz);
  JsonDocument d;
  d["ok"] = true;
  d["ack"] = STATE_NAMES[s];
  if (prog >= 0) d["progress"] = prog;
  if (motion != MO_NONE) d["motion"] = MOTION_NAMES[motion];
  if (bz >= 0) d["buzz"] = BUZZ_PATTERNS[bz].name;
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

static const char *lastEvent = nullptr; static uint32_t lastEventAt = 0;
static void emitEvent(const char *name, int extra = -1) {
  lastEvent = name; lastEventAt = millis();       // also shown in GET /status for Wi-Fi clients
  JsonDocument d; d["event"] = name;
  if (extra >= 0) d["brightness"] = extra;
  serializeJson(d, Serial); Serial.print('\n');  // events always go to USB
}

// ------------------------------------------------------------------ Wi-Fi (optional)
// Off until `./grokface wifi setup` stores a network over USB. USB keeps working the same either way.
// Once joined, the board answers at http://<host>.local/ with the same JSON as USB:
//   POST /cmd   one JSON command, reply is the same JSON line USB would print
//   GET  /status  ping reply plus Wi-Fi details and the last button/IMU event
//   GET  /        a small page with a button per face
enum WifiPhase : uint8_t { WF_OFF, WF_CONNECTING, WF_UP, WF_FAILED };
static const char *WIFI_PHASE_NAMES[] = {"off", "connecting", "connected", "failed"};
static Preferences prefs;
static WebServer web(HTTP_PORT);
static WifiPhase wfPhase = WF_OFF;
static char wfSsid[33] = "", wfPass[65] = "", wfHost[32] = WIFI_DEFAULT_HOST, wfToken[33] = "";
static uint32_t wfSince = 0, wfAnnounceAt = 0;
static volatile uint8_t wfReason = 0;           // last disconnect reason from the Wi-Fi driver
static bool wfAnnounce = false, webStarted = false, wfEventsHooked = false, mdnsUp = false;
static void mdnsStop() { if (mdnsUp) { MDNS.end(); mdnsUp = false; } }

static const char *wifiReasonName(uint8_t r) {
  switch (r) {
    case 0: return "";
    case 201: case 210: case 211: case 212: return "network_not_found";   // NO_AP_FOUND and its variants
    case 2: case 15: case 202: case 204: return "wrong_password";        // auth expired, 4-way handshake, auth fail
    default: return "disconnected";
  }
}

static void wifiLoadPrefs() {
  prefs.begin("grokface", true);
  prefs.getString("ssid", wfSsid, sizeof(wfSsid));
  prefs.getString("pass", wfPass, sizeof(wfPass));
  if (!prefs.getString("host", wfHost, sizeof(wfHost))) strcpy(wfHost, WIFI_DEFAULT_HOST);
  if (!wfHost[0]) strcpy(wfHost, WIFI_DEFAULT_HOST);
  prefs.getString("token", wfToken, sizeof(wfToken));
  prefs.end();
}

static void wifiFill(JsonObject w) {
  w["status"] = WIFI_PHASE_NAMES[wfPhase];
  if (wfSsid[0]) w["ssid"] = wfSsid;
  char h[40]; snprintf(h, sizeof(h), "%s.local", wfHost); w["host"] = h;
  if (wfPhase == WF_UP) { w["ip"] = WiFi.localIP().toString(); w["rssi"] = WiFi.RSSI(); }
  const char *rn = wifiReasonName(wfReason);
  if (wfPhase != WF_UP && rn[0]) w["reason"] = rn;
  w["token"] = wfToken[0] != 0;
  w["free_heap"] = ESP.getFreeHeap();
}

static void announce(FaceState s, const char *text, uint32_t ms) {
  // Only take over the screen if nobody sent a face since Wi-Fi started joining.
  if (!wfAnnounce || (lastMsg && lastMsg >= wfAnnounceAt)) { wfAnnounce = false; return; }
  setState(s, text, -1, ms);
}

static void webSetup();
static void wifiBegin() {
  wfReason = 0;
  WiFi.disconnect();
  WiFi.begin(wfSsid, wfPass[0] ? wfPass : nullptr);
}

static void wifiStart(bool show) {
  if (!wfSsid[0]) return;
  if (!wfEventsHooked) {
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) { wfReason = info.wifi_sta_disconnected.reason; },
                 ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    wfEventsHooked = true;
  }
  WiFi.persistent(false);                     // we keep our own copy in NVS
  WiFi.setHostname(wfHost);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                       // answer requests fast instead of saving a little power
  WiFi.setAutoReconnect(true);
  wifiBegin();
  wfPhase = WF_CONNECTING; wfSince = millis();
  if (!webStarted) { webSetup(); web.begin(); webStarted = true; }
  wfAnnounce = show; wfAnnounceAt = millis();
  if (show) { char t[64]; snprintf(t, sizeof(t), "Joining Wi-Fi\n%s", wfSsid); setState(ST_THINKING, t, -1, WIFI_CONNECT_TIMEOUT_MS + 5000); }
}

static void wifiStop() {
  mdnsStop();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wfPhase = WF_OFF; wfReason = 0; wfAnnounce = false;
}

static void wifiEmit(const char *status) {
  JsonDocument d; d["event"] = "wifi"; d["status"] = status;
  if (wfPhase == WF_UP) d["ip"] = WiFi.localIP().toString();
  const char *rn = wifiReasonName(wfReason);
  if (wfPhase != WF_UP && rn[0]) d["reason"] = rn;
  serializeJson(d, Serial); Serial.print('\n');
}

static void wifiLoop(uint32_t now) {
  if (wfPhase == WF_OFF) return;
  bool up = WiFi.status() == WL_CONNECTED;
  if (up && wfPhase != WF_UP) {
    wfPhase = WF_UP; wfSince = now; wfReason = 0;
    mdnsStop();
    if ((mdnsUp = MDNS.begin(wfHost))) {
      MDNS.addService("http", "tcp", HTTP_PORT);
      MDNS.addServiceTxt("http", "tcp", "board", "grokface");
      MDNS.addServiceTxt("http", "tcp", "v", FW_VERSION);
    }
    char t[64]; snprintf(t, sizeof(t), "%s.local\n%s", wfHost, WiFi.localIP().toString().c_str());
    announce(ST_DONE, t, WIFI_ANNOUNCE_MS);
    wfAnnounce = false;
    wifiEmit("connected");
  } else if (!up && wfPhase == WF_UP) {
    wfPhase = WF_CONNECTING; wfSince = now;    // dropped: the driver reconnects on its own
    wifiEmit("connecting");
  } else if (!up && wfPhase == WF_CONNECTING && elapsedOver(now, wfSince, WIFI_CONNECT_TIMEOUT_MS)) {
    wfPhase = WF_FAILED; wfSince = now;
    const char *rn = wifiReasonName(wfReason);
    announce(ST_CONFUSED, !strcmp(rn, "wrong_password") ? "Wi-Fi password?" :
                          !strcmp(rn, "network_not_found") ? "Can't find Wi-Fi" : "No Wi-Fi yet", 20000);
    wfAnnounce = false;
    wifiEmit("failed");
  } else if (!up && wfPhase == WF_FAILED && elapsedOver(now, wfSince, WIFI_RETRY_MS)) {
    wfSince = now;
    wifiBegin();                               // keep trying in the background, stays "failed" until it joins
  }
  if (webStarted) web.handleClient();
}

// ------------------------------------------------------------------ buzzer and vibration motor
// A small task plays patterns so step timing does not wait on frame drawing.
// The onboard buzzer is passive: it needs a square wave, and the pin must end low.
#if ESP_ARDUINO_VERSION_MAJOR >= 3
#define LEDC_ATTACH(pin, ch, hz, bits) ledcAttach(pin, hz, bits)   // picks a free channel. The backlight already holds channel 0 here
#define LEDC_FREQ(pin, ch, hz, bits)   ledcChangeFrequency(pin, hz, bits)
#define LEDC_DUTY(pin, ch, d)          ledcWrite(pin, d)
#else
#define LEDC_ATTACH(pin, ch, hz, bits) (ledcSetup(ch, hz, bits), ledcAttachPin(pin, ch), true)
#define LEDC_FREQ(pin, ch, hz, bits)   ledcChangeFrequency(ch, hz, bits)
#define LEDC_DUTY(pin, ch, d)          ledcWrite(ch, d)
#endif
#define BZ_CH 0              // core 2 only. analogWrite puts the backlight on channel 7 there
#define HAPTIC_CH 2
#define BZ_MAX_STEPS 8
struct BuzzReq { BuzzStep s[BZ_MAX_STEPS]; uint8_t n; };
static QueueHandle_t bzq = nullptr;
static volatile int bzVolume = BUZZ_VOLUME_DEFAULT;
static volatile bool bzHaptic = HAPTIC_DEFAULT_ON;
static bool bzReady = false;
static const bool HAPTIC_HW = PIN_HAPTIC >= 0;

static void buzzHw(uint16_t hz) {
  if (!bzReady) return;
  uint32_t d = buzzDuty(bzVolume);
  if (hz && d) { LEDC_FREQ(PIN_BUZZER, BZ_CH, hz, 10); LEDC_DUTY(PIN_BUZZER, BZ_CH, d); }
  else LEDC_DUTY(PIN_BUZZER, BZ_CH, 0);
#ifdef BUZZ_DEBUG
  if (hz) delay(30);
  if (hz) Serial.printf("{\"buzz_hw\":{\"hz\":%u,\"duty\":%u,\"vol\":%d,\"rd_duty\":%u,\"rd_freq\":%u,\"sel\":%u}}\n", hz, (unsigned)d, (int)bzVolume, (unsigned)ledcRead(BZ_CH), (unsigned)ledcReadFreq(BZ_CH), (unsigned)GPIO.func_out_sel_cfg[PIN_BUZZER].func_sel);
#endif
#if PIN_HAPTIC >= 0
  LEDC_DUTY(PIN_HAPTIC, HAPTIC_CH, (hz && bzHaptic) ? HAPTIC_DUTY : 0);
#endif
}

static void buzzTask(void *) {
  BuzzReq r;
  for (;;) {
    if (xQueueReceive(bzq, &r, portMAX_DELAY) != pdTRUE) continue;
  play:
    imuMuteUntil = millis() + buzzTotalMs(r.s, r.n) + BUZZ_IMU_SETTLE_MS;
    for (uint8_t i = 0; i < r.n; i++) {
      buzzHw(r.s[i].hz);
      BuzzReq next;
      if (xQueueReceive(bzq, &next, pdMS_TO_TICKS(r.s[i].ms)) == pdTRUE) { r = next; buzzHw(0); goto play; }  // a newer buzz wins
    }
    buzzHw(0);
  }
}

static void buzzInit() {
  prefs.begin("gfbuzz", false);                 // read-write so a board that never saved a volume creates the namespace instead of logging NOT_FOUND
  bzVolume = constrain((int)prefs.getInt("vol", BUZZ_VOLUME_DEFAULT), 0, 100);
  bzHaptic = prefs.getBool("haptic", HAPTIC_DEFAULT_ON);
  prefs.end();
  bzReady = LEDC_ATTACH(PIN_BUZZER, BZ_CH, 2700, 10);
  if (bzReady) LEDC_DUTY(PIN_BUZZER, BZ_CH, 0);
  else { pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW); }
#if PIN_HAPTIC >= 0
  pinMode(PIN_HAPTIC, OUTPUT); digitalWrite(PIN_HAPTIC, LOW);
  if (LEDC_ATTACH(PIN_HAPTIC, HAPTIC_CH, HAPTIC_PWM_HZ, 8)) LEDC_DUTY(PIN_HAPTIC, HAPTIC_CH, 0);
#endif
  bzq = xQueueCreate(2, sizeof(BuzzReq));
  xTaskCreatePinnedToCore(buzzTask, "buzz", 2048, nullptr, 2, nullptr, 1);
}

static bool buzzPlay(const BuzzStep *s, uint8_t n) {
  if (!bzq) return false;
  BuzzReq r; r.n = n > BZ_MAX_STEPS ? BZ_MAX_STEPS : n;
  for (uint8_t i = 0; i < r.n; i++) r.s[i] = s[i];
  if (xQueueSend(bzq, &r, 0) != pdTRUE) { xQueueReset(bzq); xQueueSend(bzq, &r, 0); }
  return true;
}
static void buzzFill(JsonObject b) {
  b["volume"] = (int)bzVolume; b["haptic"] = (bool)bzHaptic; b["haptic_hw"] = HAPTIC_HW; b["ready"] = bzReady;
}

// -1 no buzz asked for, -2 unknown name, else a BUZZ_PATTERNS index.
static int buzzForMessage(JsonDocument &doc) {
  const char *b = doc["buzz"] | (const char *)nullptr;
  if (!b || !b[0] || !strcmp(b, "none")) return -1;
  int i = findBuzzPattern(b);
  return i < 0 ? -2 : i;
}
static void buzzPattern(int i) { if (i >= 0) buzzPlay(BUZZ_PATTERNS[i].steps, BUZZ_PATTERNS[i].n); }

// {"cmd":"buzz", ...} and {"cmd":"buzz_config", ...}. Returns false when cmd is something else.
static bool buzzCommand(const char *cmd, JsonDocument &doc) {
  if (!strcmp(cmd, "buzz")) {
    const char *pat = doc["pattern"] | (const char *)nullptr;
    JsonDocument d; d["ok"] = true; d["ack"] = "buzz";
    if (pat && !strcmp(pat, "stop")) { buzzPlay(nullptr, 0); d["pattern"] = "stop"; reply(d); return true; }
    if (pat) {
      int i = findBuzzPattern(pat);
      if (i < 0) { replyErr("unknown_buzz"); return true; }
      buzzPlay(BUZZ_PATTERNS[i].steps, BUZZ_PATTERNS[i].n);
      d["pattern"] = BUZZ_PATTERNS[i].name; d["ms"] = buzzTotalMs(BUZZ_PATTERNS[i].steps, BUZZ_PATTERNS[i].n);
    } else {
      BuzzStep one = {(uint16_t)constrain((int)(doc["hz"] | 2700), 200, 8000), (uint16_t)constrain((int)(doc["ms"] | 120), 10, BUZZ_MAX_MS)};
      buzzPlay(&one, 1);
      d["hz"] = one.hz; d["ms"] = one.ms;
    }
    buzzFill(d["buzz"].to<JsonObject>());
    reply(d); return true;
  }
  if (!strcmp(cmd, "buzz_config")) {
    if (!doc["volume"].isNull()) bzVolume = constrain((int)(doc["volume"] | BUZZ_VOLUME_DEFAULT), 0, 100);
    if (!doc["haptic"].isNull()) bzHaptic = doc["haptic"].as<bool>();
    prefs.begin("gfbuzz", false); prefs.putInt("vol", bzVolume); prefs.putBool("haptic", bzHaptic); prefs.end();
    JsonDocument d; d["ok"] = true; d["ack"] = "buzz_config"; buzzFill(d["buzz"].to<JsonObject>()); reply(d);
    return true;
  }
  return false;
}

#ifdef GROKFACE_BEEP_DIAG
// ---- Buzzer diagnostic (build env "diag"). Plays five labelled phases on GPIO42 so you can tell which one is audible.
//   1 bit-bang 2.7 kHz   2 bit-bang 4 kHz   3 LEDC 2.7 kHz   4 LEDC 4 kHz   5 one DC click
static void diagScreen(const char *big, const char *l2, const char *l3) {
  cv->fillScreen(0x0000);
  cv->setFont(nullptr); cv->setTextColor(0xFFFF); cv->setTextWrap(false);
  cv->setTextSize(5); cv->setCursor(10, 30); cv->print(big);
  cv->setTextSize(3); cv->setCursor(10, 100); cv->print(l2);
  cv->setTextSize(2); cv->setCursor(10, 150); cv->print(l3);
  lcd_push_frame();
  analogWrite(PIN_LCD_BL, 255);
}
static void diagBitbang(uint32_t hz, uint32_t ms) {
  ledcDetachPin(PIN_BUZZER);
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, LOW);
  const uint32_t half = 500000UL / hz;
  uint32_t t0 = millis(), next = micros(); bool lvl = false;
  while (millis() - t0 < ms) {
    lvl = !lvl; digitalWrite(PIN_BUZZER, lvl ? HIGH : LOW);
    next += half; while ((int32_t)(micros() - next) < 0) {}
  }
  digitalWrite(PIN_BUZZER, LOW);
}
static void diagLedc(uint32_t hz, uint32_t ms) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PIN_BUZZER, hz, 10); ledcWrite(PIN_BUZZER, 512); delay(ms); ledcWrite(PIN_BUZZER, 0);
#else
  ledcSetup(0, hz, 10); ledcAttachPin(PIN_BUZZER, 0); ledcWrite(0, 512); delay(ms); ledcWrite(0, 0);
#endif
}
static void diagClick() {
  ledcDetachPin(PIN_BUZZER);
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, HIGH); delay(300); digitalWrite(PIN_BUZZER, LOW);
}
static void runBeepDiag(bool atBoot) {
  imuMuteUntil = millis() + 22000;
  Serial.printf("{\"diag\":\"start\",\"v\":\"%s\",\"boot\":%s,\"t_ms\":%lu}\n", FW_VERSION, atBoot ? "true" : "false", (unsigned long)millis());
  diagScreen("BEEP TEST", "starting", "listen for 5 beeps");
  delay(2500);
  struct Ph { const char *l1, *l2, *kind; uint32_t hz; };
  static const Ph ph[] = {
    {"BEEP 1", "bitbang 2.7k", "bitbang", 2700}, {"BEEP 2", "bitbang 4k", "bitbang", 4000},
    {"BEEP 3", "LEDC 2.7k", "ledc", 2700},       {"BEEP 4", "LEDC 4k", "ledc", 4000},
    {"BEEP 5", "DC click", "click", 0},
  };
  for (int i = 0; i < 5; i++) {
    diagScreen(ph[i].l1, ph[i].l2, "now");
    Serial.printf("{\"diag\":\"phase\",\"n\":%d,\"label\":\"%s %s\",\"kind\":\"%s\",\"hz\":%lu,\"t_ms\":%lu}\n", i + 1, ph[i].l1, ph[i].l2, ph[i].kind, (unsigned long)ph[i].hz, (unsigned long)millis());
    if (ph[i].kind[0] == 'b') diagBitbang(ph[i].hz, 1000);
    else if (ph[i].kind[0] == 'l') diagLedc(ph[i].hz, 1000);
    else diagClick();
    Serial.printf("{\"diag\":\"phase_done\",\"n\":%d,\"t_ms\":%lu}\n", i + 1, (unsigned long)millis());
    diagScreen(ph[i].l1, ph[i].l2, "done");
    delay(700);
  }
  // hand the pin back to the normal buzzer path
#if ESP_ARDUINO_VERSION_MAJOR < 3
  ledcSetup(0, 2700, 10); ledcAttachPin(PIN_BUZZER, 0); ledcWrite(0, 0);
#endif
  diagScreen("DIAG DONE", "normal mode", "");
  delay(1200);
  Serial.printf("{\"diag\":\"end\",\"t_ms\":%lu}\n", (unsigned long)millis());
  blCur = 255;
  setState(ST_IDLE, nullptr, -1, 0);
}
#endif

// ---- USB / Wi-Fi commands
static void replyWifi(const char *ack) {
  JsonDocument d; d["ok"] = true; d["ack"] = ack; wifiFill(d["wifi"].to<JsonObject>()); reply(d);
}

static bool validHost(const char *h) {
  size_t n = strlen(h);
  if (n < 1 || n > 31 || h[0] == '-' || h[n - 1] == '-') return false;
  for (size_t i = 0; i < n; i++) if (!(islower((unsigned char)h[i]) || isdigit((unsigned char)h[i]) || h[i] == '-')) return false;
  return true;
}

static bool wifiCommand(const char *cmd, JsonDocument &doc) {
  if (!strcmp(cmd, "wifi_status")) { replyWifi("wifi_status"); return true; }
  if (!strcmp(cmd, "wifi_set") || !strcmp(cmd, "wifi_forget")) {
    if (fromNet) { replyErr("usb_only"); return true; }   // nobody on the network can move the board to another network
    if (!strcmp(cmd, "wifi_forget")) {
      wifiStop();
      prefs.begin("grokface", false); prefs.clear(); prefs.end();
      wfSsid[0] = wfPass[0] = wfToken[0] = 0; strcpy(wfHost, WIFI_DEFAULT_HOST);
      replyWifi("wifi_forget"); return true;
    }
    const char *ssid = doc["ssid"] | "";
    const char *pass = doc["pass"] | "";
    const char *host = doc["host"] | WIFI_DEFAULT_HOST;
    const char *token = doc["token"] | "";
    if (!ssid[0] || strlen(ssid) > 32) { replyErr("bad_ssid"); return true; }
    if (strlen(pass) > 63 || (pass[0] && strlen(pass) < 8)) { replyErr("bad_password"); return true; }  // WPA2 needs 8..63
    if (!validHost(host)) { replyErr("bad_host"); return true; }
    if (strlen(token) > 32) { replyErr("bad_token"); return true; }
    strcpy(wfSsid, ssid); strcpy(wfPass, pass); strcpy(wfHost, host); strcpy(wfToken, token);
    prefs.begin("grokface", false);
    prefs.putString("ssid", wfSsid); prefs.putString("pass", wfPass);
    prefs.putString("host", wfHost); prefs.putString("token", wfToken);
    prefs.end();
    if (wfPhase != WF_OFF) wifiStop();
    wifiStart(true);
    replyWifi("wifi_set"); return true;
  }
  if (!strcmp(cmd, "wifi_scan")) {
    if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks();                         // blocks for about 2 to 4 seconds
    for (int tries = 0; n < 0 && tries < 3; tries++) {  // the radio may be busy joining, try again shortly
      delay(800); n = WiFi.scanNetworks();
    }
    JsonDocument d; d["ok"] = true; d["ack"] = "wifi_scan";
    JsonArray a = d["networks"].to<JsonArray>();
    for (int i = 0; i < n && a.size() < 20; i++) {
      String s = WiFi.SSID(i);
      if (!s.length()) continue;
      bool dup = false;
      for (JsonVariant v : a) if (s == (const char *)v["ssid"]) { dup = true; break; }
      if (dup) continue;
      JsonObject o = a.add<JsonObject>();
      o["ssid"] = s; o["rssi"] = WiFi.RSSI(i); o["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();
    if (wfPhase == WF_OFF) WiFi.mode(WIFI_OFF);
    reply(d); return true;
  }
  return false;
}

// ---- HTTP
static void webSend(int code, const String &body, const char *type = "application/json") {
  web.sendHeader("Access-Control-Allow-Origin", "*");
  web.sendHeader("Cache-Control", "no-store");
  web.send(code, type, body);
}

static bool tokenOk() {
  if (!wfToken[0]) return true;
  if (web.header("X-Grokface-Token") == wfToken) return true;
  if (web.hasArg("token") && web.arg("token") == wfToken) return true;
  return false;
}

static char netLine[RX_MAX];
static void webCmd() {
  if (!tokenOk()) { webSend(401, "{\"ok\":false,\"err\":\"bad_token\"}\n"); return; }
  if (web.hasArg("plain")) {                     // JSON body (Content-Type: application/json)
    const String &b = web.arg("plain");
    if (b.length() >= RX_MAX) { webSend(400, "{\"ok\":false,\"err\":\"line_too_long\"}\n"); return; }
    strlcpy(netLine, b.c_str(), sizeof(netLine));
  } else {
    // Form fields or query string, for curl -d state=done or a browser link:
    //   /cmd?state=excited&text=Hi&motion=bounce
    // A JSON body sent without a Content-Type arrives here as one odd field name, so accept that too.
    JsonDocument d;
    for (int i = 0; i < web.args(); i++) {
      String k = web.argName(i), v = web.arg(i);
      if (k.startsWith("{")) { strlcpy(netLine, (v.length() ? k + "=" + v : k).c_str(), sizeof(netLine)); d.clear(); goto run; }
      if (k == "token") continue;
      if (k == "progress" || k == "ttl" || k == "value") d[k] = v.toInt(); else d[k] = v;
    }
    if (d.isNull()) { webSend(400, "{\"ok\":false,\"err\":\"empty_body\"}\n"); return; }
    serializeJson(d, netLine, sizeof(netLine));
  }
run:
  {
    String out;
    replyCapture = &out; fromNet = true;
    handleLine(netLine);
    replyCapture = nullptr; fromNet = false;
    webSend(out.indexOf("\"ok\":true") >= 0 ? 200 : 400, out);
  }
}

static void webStatus() {
  String out;
  replyCapture = &out; fromNet = true;
  JsonDocument d;
  d["ok"] = true; d["ack"] = "status"; d["state"] = STATE_NAMES[state];
  addText(d);
  if (progress >= 0) d["progress"] = progress;
  d["uptime_s"] = millis() / 1000; d["imu"] = imuOk; d["v"] = FW_VERSION;
  buzzFill(d["buzz"].to<JsonObject>());
  if (lastEvent) { d["last_event"] = lastEvent; d["last_event_age_s"] = (millis() - lastEventAt) / 1000; }
  wifiFill(d["wifi"].to<JsonObject>());
  reply(d);
  replyCapture = nullptr; fromNet = false;
  webSend(200, out);
}

static void webSetup() {
  static const char *hdrs[] = {"X-Grokface-Token"};
  web.collectHeaders(hdrs, 1);
  web.on("/", HTTP_GET, [] { webSend(200, FPSTR(WEB_PAGE), "text/html"); });
  web.on("/status", HTTP_GET, webStatus);
  web.on("/cmd", HTTP_POST, webCmd);
  web.on("/cmd", HTTP_GET, webCmd);
  web.on("/cmd", HTTP_OPTIONS, [] {
    web.sendHeader("Access-Control-Allow-Origin", "*");
    web.sendHeader("Access-Control-Allow-Headers", "Content-Type, X-Grokface-Token");
    web.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    web.send(204);
  });
  web.onNotFound([] { webSend(404, "{\"ok\":false,\"err\":\"not_found\",\"try\":\"POST /cmd, GET /status\"}\n"); });
}

// Small Wi-Fi mark in the top right corner while the board has a network saved but is not on it.
// Arcs blink while joining, a slash means it gave up for now (it keeps retrying).
static void drawWifiMark(uint32_t now) {
  if (wfPhase != WF_CONNECTING && wfPhase != WF_FAILED) return;
  if (wfPhase == WF_CONNECTING && (now / 500) % 2) return;
  const int x = LCD_W - 20, y = 24;
  cv->fillCircle(x, y, 2, COL_DIM);
  cv->drawCircleHelper(x, y, 7, 1 | 2, COL_DIM);
  cv->drawCircleHelper(x, y, 12, 1 | 2, COL_DIM);
  if (wfPhase == WF_FAILED) { cv->drawLine(x - 11, y - 12, x + 9, y + 3, COL_DIM); cv->drawLine(x - 10, y - 12, x + 10, y + 3, COL_DIM); }
}


static void render(uint32_t now) {
  RenderIn in;
  in.now = now; in.state = state; in.stateSince = stateSince;
  in.motion = motion; in.motionStart = motionStart;
  in.exiting = exiting; in.exitState = exitState; in.exitStateSince = exitStateSince; in.exitStart = exitStart;
  in.nLines = nLines; in.lines = lines; in.progress = progress;
  in.rxKind = rxKind; in.rxStart = rxStart;
  renderFace(in);
  drawWifiMark(now);
  float rt = (now - rxStart) / 1000.0f;
  if ((rxKind == RX_POKE && rt >= POKE_S) || (rxKind == RX_WAKE && rt >= WAKE_S) || (rxKind == RX_DIZZY && rt >= DIZZY_S)) rxKind = RX_NONE;
}

// ------------------------------------------------------------------ main
void setup() {
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);
  lcd_init();
  buzzInit();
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
#ifdef GROKFACE_BEEP_DIAG
  delay(2500);                                   // give a serial monitor time to attach after reset
  runBeepDiag(true);                             // before Wi-Fi so nothing else is running
#endif
  wifiLoadPrefs();
  wifiStart(true);                               // does nothing until a network is saved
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
  // Commands can arrive inside pollSerial and wifiLoop, so read the clock again after each.
  // A stale `now` here sent every face that came in over Wi-Fi straight back to idle.
  pollSerial();
  wifiLoop(millis());
#ifdef GROKFACE_BEEP_DIAG
  if (diagPending) { diagPending = false; runBeepDiag(false); }
#endif
  uint32_t now = millis();
  pollInputs(now);
  checkTimeouts(now);

  float blTarget = (state == ST_SLEEPING) ? min(BL_SLEEP, blActive) : blActive;
  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;
    blCur = lerpf(blCur, blTarget, 0.08f);
    if (fabsf(blCur - blTarget) < 1) blCur = blTarget;
    analogWrite(PIN_LCD_BL, (int)blCur);
    render(millis());                          // fresh clock, so nothing set this loop looks like it started in the future
    lcd_push_frame();
  } else {
    delay(1);
  }
}
