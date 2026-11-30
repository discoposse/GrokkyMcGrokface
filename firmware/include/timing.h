#pragma once
#include <stdint.h>
// Has more than `ms` passed between `since` and `now`?
// `since` can be a little newer than `now` when a command lands after the loop read the clock
// (an HTTP request takes a few ms). Plain `now - since` then wraps to about 49 days and every
// timer fires at once, which sent a fresh face straight back to idle. Treat that as "no time passed".
static inline bool elapsedOver(uint32_t now, uint32_t since, uint32_t ms) {
  int32_t d = (int32_t)(now - since);
  return d > 0 && (uint32_t)d > ms;
}
