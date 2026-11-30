// Host unit test for the firmware's timer check. Run: firmware/test/run.sh
#include <cstdio>
#include "../include/timing.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
  // Normal cases
  CHECK(!elapsedOver(1000, 1000, 500));
  CHECK(!elapsedOver(1500, 1000, 500));
  CHECK(elapsedOver(1501, 1000, 500));
  // The Wi-Fi bug: the loop read the clock at 1000, then an HTTP command set the face at 1004.
  // That must not count as "the hold ran out".
  CHECK(!elapsedOver(1000, 1004, 20000));
  CHECK(!elapsedOver(1000, 1001, 0));
  // millis() wrapping after 49.7 days still works
  CHECK(elapsedOver(100u, 0xFFFFFF00u, 300));
  CHECK(!elapsedOver(100u, 0xFFFFFF00u, 400));
  std::printf(fails ? "%d failed\n" : "timing_test passed\n", fails);
  return fails ? 1 : 0;
}
