// Minimal Arduino shim so face_render.h and Adafruit GFX build on a desktop.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <algorithm>
#include "Print.h"
using std::min; using std::max;
typedef bool boolean;
#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
#define TWO_PI 6.283185307179586476925286766559
#define DEG_TO_RAD 0.017453292519943295769236907684886
#ifndef constrain
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#endif
#define _BV(b) (1UL << (b))
#define PROGMEM
#define radians(d) ((d) * DEG_TO_RAD)
class __FlashStringHelper;
class String {
 public:
  String(const char *s = "") : s_(s) {}
  unsigned int length() const { return strlen(s_); }
  const char *c_str() const { return s_; }
 private:
  const char *s_;
};
inline long random(long a, long b) { return b <= a ? a : a + (rand() % (b - a)); }
inline long random(long b) { return random(0, b); }
