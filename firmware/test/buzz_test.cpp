// Host unit test for the buzz pattern table. Run: firmware/test/run.sh
#include <cstdio>
#include <cstring>
#include "../include/buzz_patterns.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
  // Every pattern fits the firmware's 8-step request, starts with a tone, ends with a tone, and stays short.
  for (int i = 0; i < N_BUZZ_PATTERNS; i++) {
    const BuzzPattern &p = BUZZ_PATTERNS[i];
    CHECK(p.n >= 1 && p.n <= 8);
    CHECK(p.steps[0].hz > 0 && p.steps[p.n - 1].hz > 0);
    CHECK(buzzTotalMs(p.steps, p.n) <= 1000);
    for (int k = 0; k < p.n; k++) CHECK(p.steps[k].ms >= 40);
    CHECK(findBuzzPattern(p.name) == i);
  }
  // Names the relay and the CLI use
  CHECK(findBuzzPattern("done") == findBuzzPattern("chirp"));
  CHECK(findBuzzPattern("needs_you") == findBuzzPattern("double"));
  CHECK(findBuzzPattern("waiting_on_you") == findBuzzPattern("double"));
  CHECK(findBuzzPattern("error") == findBuzzPattern("alert"));
  CHECK(findBuzzPattern("nope") == -1);
  CHECK(findBuzzPattern(nullptr) == -1);
  // Step lookup: double is 120 on, 120 off, 120 on
  int d = findBuzzPattern("double");
  const BuzzPattern &p = BUZZ_PATTERNS[d];
  CHECK(buzzStepAt(p.steps, p.n, 0) == 0);
  CHECK(buzzStepAt(p.steps, p.n, 119) == 0);
  CHECK(buzzStepAt(p.steps, p.n, 120) == 1);
  CHECK(buzzStepAt(p.steps, p.n, 359) == 2);
  CHECK(buzzStepAt(p.steps, p.n, 360) == -1);
  // Volume: 0 silent, 100 is a 50% square wave at 10 bits, never above it
  CHECK(buzzDuty(0) == 0);
  CHECK(buzzDuty(-5) == 0);
  CHECK(buzzDuty(100) == 512);
  CHECK(buzzDuty(250) == 512);
  CHECK(buzzDuty(50) == 256);
  CHECK(buzzDuty(1) > 0);
  std::printf(fails ? "%d failed\n" : "buzz_test passed\n", fails);
  return fails ? 1 : 0;
}
