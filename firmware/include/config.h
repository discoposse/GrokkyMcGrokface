#pragma once
// Behaviour and timing. Visual style lives in face_style.h.
#define FRAME_MS            40                    // ~25 fps target
#define ACTIVE_HOLD_MS      (5UL * 60 * 1000)     // thinking/working/error fall back to idle after this with no new message
#define WAITING_HOLD_MS     (30UL * 60 * 1000)    // waiting_on_you holds longer
#define DONE_HOLD_MS        (20UL * 1000)         // done shows briefly, then idle
#define SLEEP_AFTER_MS      (20UL * 60 * 1000)    // idle this long -> sleeping
#define BL_ACTIVE_DEFAULT   255                   // backlight 0..255
#define BL_SLEEP            40
#define BLINK_MS            170
#define BLINK_MIN_GAP_MS    2800
#define BLINK_MAX_GAP_MS    6500
#define RX_MAX              600                   // max JSON line length
#define CELEB_S             2.4f                  // length of the "nice" reaction in seconds (celebrate state, and on entering done)

// ---- BOOT button (GPIO0) ----
#define BTN_DEBOUNCE_MS     30
#define BTN_LONG_MS         800                   // hold this long for boot_long (cycles brightness)
static const int BRIGHTNESS_STEPS[] = {255, 170, 90, 35};

// ---- IMU gestures (QMI8658, accel +-4g, 500 Hz). "Jerk" = change in acceleration between consecutive samples, in g. ----
#define IMU_SAMPLE_MS       2
#define IMU_JERK_SPIKE_G    0.55f                 // a sample-to-sample change above this counts as one hit. Typing and desk vibration sit well below ~0.2 g
#define IMU_SPIKE_GAP_MS    70                    // hits closer than this merge into one (case ringing)
#define IMU_CLUSTER_QUIET_MS 330                  // quiet time that ends a group of hits: 1 hit = tap, 2 = double tap
#define IMU_SHAKE_HITS      6                     // this many hits inside IMU_SHAKE_WINDOW_MS = shake
#define IMU_SHAKE_WINDOW_MS 1000
#define IMU_SHAKE_JERK_G    0.9f                  // shake hits must also be this strong (a firm shake, not a tap)
#define IMU_COOLDOWN_MS     1500                  // quiet period after a shake
#define IMU_BOOT_IGNORE_MS  1500                  // ignore the IMU right after boot

// ---- Short reactions ----
#define POKE_S   0.8f
#define WAKE_S   0.7f
#define DIZZY_S  2.4f
