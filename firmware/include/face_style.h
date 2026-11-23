#pragma once
// =====================================================================
//  grokface style. Everything visual you may want to swap is here.
//
//  PLACEHOLDER SHAPE SET: soft rounded "plate", two rounded pill eyes,
//  thin arc mouth. Not yet matched to the Grok Bot app shapes. To match,
//  change the palette, the eye geometry and EYE_ROUNDNESS below.
//  EYE_ROUNDNESS 100 = full pill/circle, 0 = square corners.
// =====================================================================

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// ---- Palette: dark background, warm off-white, ONE muted accent ----
#define COL_BG       RGB565(0x0B, 0x0C, 0x0F)
#define COL_PLATE    RGB565(0x17, 0x19, 0x1E)   // face plate fill
#define COL_TRACK    RGB565(0x24, 0x27, 0x2D)   // progress track
#define COL_FG       RGB565(0xEC, 0xE9, 0xE2)   // eyes
#define COL_DIM      RGB565(0x74, 0x78, 0x80)   // mouth, sleep marks
#define COL_TEXT     RGB565(0xC8, 0xC5, 0xBE)   // status text
#define COL_ACCENT   RGB565(0x8F, 0xA8, 0xC4)   // muted slate blue

// ---- Face plate (soft rounded square behind the face) ----
#define PLATE_ENABLED 1
#define PLATE_X   20
#define PLATE_Y   8
#define PLATE_W   240
#define PLATE_H   150
#define PLATE_R   44

// ---- Eyes ----
#define SCREEN_CX     140
#define EYE_CY        66
#define EYE_SPACING   64     // centre-to-centre
#define EYE_W         30
#define EYE_H         46
#define EYE_ROUNDNESS 100    // % of half the short side used as corner radius
#define EYE_LINE_W    7      // stroke for happy / closed / X eyes

// ---- Mouth ----
#define MOUTH_CY      116
#define MOUTH_LINE_W  4

// ---- Motion ----
#define BREATH_PERIOD_S 4.5f
#define BREATH_AMP_PX   2.5f
#define EASE            0.18f  // 0..1 per frame, how fast eyes glide to new pose

// ---- Status text + progress ----
#define TEXT_MAX_W    244
#define TEXT_Y1       190    // baseline of line 1 when 2 lines
#define TEXT_Y2       212
#define TEXT_Y_SINGLE 202
#define PROG_X        80
#define PROG_Y        228
#define PROG_W        120
#define PROG_H        4

// ---- Full-screen layout (no text, no progress): face scaled up, eased in/out ----
#define FULL_SCALE    1.5f
#define FULL_PLATE_X  6
#define FULL_PLATE_Y  6
#define FULL_PLATE_W  268
#define FULL_PLATE_H  228
#define FULL_PLATE_R  54
#define FULL_EYE_CY   88
#define FULL_MOUTH_CY 163
