#pragma once
#include <stdint.h>
#include <string.h>
// Buzz patterns for the onboard buzzer and an optional vibration motor.
// Pure data and lookups, no Arduino calls, so firmware/test can check it on a computer.
//
// A pattern is a list of steps. Each step plays a tone for `ms` milliseconds, or stays silent
// when `hz` is 0. The motor, if one is fitted, runs during every step with a tone.
// The onboard buzzer is passive, so it needs a square wave. It is loudest near 2.7 kHz.

struct BuzzStep { uint16_t hz; uint16_t ms; };
struct BuzzPattern { const char *name; const BuzzStep *steps; uint8_t n; };

static const BuzzStep BZ_TAP[]    = {{2700, 70}};
static const BuzzStep BZ_CHIRP[]  = {{2900, 80}, {0, 50}, {3600, 90}};                          // done
static const BuzzStep BZ_DOUBLE[] = {{2700, 120}, {0, 120}, {2700, 120}};                       // needs you
static const BuzzStep BZ_ALERT[]  = {{2000, 100}, {0, 80}, {2000, 100}, {0, 80}, {2000, 100}};  // error
static const BuzzStep BZ_LONG[]   = {{2500, 450}};
static const BuzzStep BZ_HELLO[]  = {{2200, 80}, {2800, 80}, {3400, 110}};

#define BZ_N(a) (uint8_t)(sizeof(a) / sizeof(a[0]))
static const BuzzPattern BUZZ_PATTERNS[] = {
  {"tap", BZ_TAP, BZ_N(BZ_TAP)},
  {"chirp", BZ_CHIRP, BZ_N(BZ_CHIRP)},
  {"double", BZ_DOUBLE, BZ_N(BZ_DOUBLE)},
  {"alert", BZ_ALERT, BZ_N(BZ_ALERT)},
  {"long", BZ_LONG, BZ_N(BZ_LONG)},
  {"hello", BZ_HELLO, BZ_N(BZ_HELLO)},
};
static const int N_BUZZ_PATTERNS = sizeof(BUZZ_PATTERNS) / sizeof(BUZZ_PATTERNS[0]);

// Friendly names that point at the patterns above.
static inline const char *buzzAlias(const char *s) {
  if (!strcmp(s, "done")) return "chirp";
  if (!strcmp(s, "needs_you") || !strcmp(s, "waiting") || !strcmp(s, "waiting_on_you")) return "double";
  if (!strcmp(s, "error")) return "alert";
  return s;
}

// Index into BUZZ_PATTERNS, or -1.
static inline int findBuzzPattern(const char *name) {
  if (!name) return -1;
  name = buzzAlias(name);
  for (int i = 0; i < N_BUZZ_PATTERNS; i++) if (!strcmp(BUZZ_PATTERNS[i].name, name)) return i;
  return -1;
}

static inline uint32_t buzzTotalMs(const BuzzStep *s, uint8_t n) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < n; i++) t += s[i].ms;
  return t;
}

// Which step is playing `elapsed` ms after the start, or -1 once the pattern is over.
static inline int buzzStepAt(const BuzzStep *s, uint8_t n, uint32_t elapsed) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < n; i++) { t += s[i].ms; if (elapsed < t) return i; }
  return -1;
}

// Volume 0..100 to LEDC duty at 10-bit resolution. A passive buzzer is loudest at 50% duty (512),
// so 100 maps there. 0 is silent.
static inline uint32_t buzzDuty(int volume) {
  if (volume <= 0) return 0;
  if (volume > 100) volume = 100;
  return (uint32_t)(volume * 512 + 50) / 100;
}
