#pragma once
// Behaviour and timing. Visual style lives in face_style.h.
#define FRAME_MS            40                    // ~25 fps target
#define ACTIVE_HOLD_MS      (5UL * 60 * 1000)     // thinking/working/error fall back to idle after this with no new message
#define WAITING_HOLD_MS     (30UL * 60 * 1000)    // waiting_on_you holds longer
#define DONE_HOLD_MS        (20UL * 1000)         // done shows briefly, then idle
#define REACT_HOLD_MS       (20UL * 1000)         // oooh, excited, grin: short reactions
#define EXPR_HOLD_MS        (60UL * 1000)         // confused, smug, stare, nervous, blank, smirk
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
#define IMU_RETRY_FAST_MS   200                   // if the sensor does not answer, ask again this often for the first ten tries
#define IMU_RETRY_SLOW_MS   5000                  // then this often, forever

// ---- Short reactions ----
#define POKE_S   0.8f
#define WAKE_S   0.7f
#define DIZZY_S  2.4f

// ---- Motion layer (seconds) ----
#define WHOOSH_S            0.60f                 // slide in from off-screen left with overshoot
#define WHOOSH_OVERSHOOT    2.2f                  // easeOutBack strength, higher = bigger overshoot
#define SLIDE_S             0.45f                 // gentle slide in, no overshoot
#define SLIDEOUT_S          0.38f                 // exit to the right before the next state shows
#define SHAKE_S             0.90f
#define BOUNCE_S            1.10f
#define LEAN_S              1.20f
#define NOD_S               0.90f

// ---- Idle and expression timing ----
#define GLANCE_S            1.10f                 // idle glance to one side and back
#define GLANCE_PX           9.0f
#define GLANCE_MIN_GAP_MS   5000
#define GLANCE_MAX_GAP_MS   11000
#define OOOH_LOOP_S         6.0f                  // the oooh sequence replays this often
#define SWEAT_PERIOD_S      2.2f                  // one sweat drop slides down per period

// ---- Buzzer and vibration motor ----
#define BUZZ_VOLUME_DEFAULT 100                   // 0..100, saved on the board by {"cmd":"buzz_config","volume":N}. 100 is a 50% square wave, the loudest this buzzer gets. 60 was a 30% duty and could not be heard
#define BUZZ_MAX_MS         2000                  // longest single tone a "buzz" command may ask for
#define HAPTIC_PWM_HZ       20000                 // above hearing, so the motor does not whine
#define HAPTIC_DUTY         255                   // 0..255 motor strength while a step plays
#define HAPTIC_DEFAULT_ON   true                  // used only when PIN_HAPTIC is set in board_pins.h
#define BUZZ_IMU_SETTLE_MS  250                   // taps are ignored while a buzz plays and this long after

// ---- Wi-Fi (optional). Nothing here is secret: the network name and password are sent once over USB
// with `./grokface wifi setup` and saved in the board's flash (NVS), never in this repo.
#define WIFI_DEFAULT_HOST       "grokface"            // board answers at grokface.local
#define WIFI_CONNECT_TIMEOUT_MS 20000                 // give up on a join attempt after this, show the "no Wi-Fi" face
#define WIFI_RETRY_MS           30000                 // then try again this often, forever
#define WIFI_ANNOUNCE_MS        15000                 // how long the address stays on screen after joining
#define HTTP_PORT               80
