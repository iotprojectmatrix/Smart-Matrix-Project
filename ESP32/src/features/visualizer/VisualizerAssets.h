// How the visualizer and the "music?" pop-up look and behave. Change them here, not in the .cpp files.
// Every name starts with VIS_ so it never clashes with another feature's assets.
#pragma once
#include <stdint.h>

constexpr uint16_t visRgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// ---- styles: the web page shows one button for each.
// Third style: the team hasn't picked it yet. Add its name here and a case in VisualizerFeature::drawFrame().
const char *const VIS_STYLE_LABELS[] = {"Spectrum bars", "Mirror wave"};
const int VIS_STYLE_COUNT = sizeof(VIS_STYLE_LABELS) / sizeof(VIS_STYLE_LABELS[0]);

const int VIS_BANDS = 16;            // bars, bass on the left, treble on the right
const int VIS_BAR_W = 3;             // 16 bars x (3 + 1 gap) = 64 pixels
const uint32_t VIS_FRAME_MS = 33;    // about 30 frames a second
const float VIS_FALL = 0.035f;       // how fast a bar drops each frame (it rises at once)
const int VIS_PEAK_HOLD = 12;        // frames a peak dot waits before it falls
const float VIS_PEAK_FALL = 0.012f;

// Spectrum bars: green, then yellow, then red near the top
const int VIS_BARS_MAX = 60;
const float VIS_YELLOW_FROM = 0.55f, VIS_RED_FROM = 0.80f;
const uint16_t VIS_GREEN = visRgb(60, 255, 120);
const uint16_t VIS_YELLOW = visRgb(255, 210, 40);
const uint16_t VIS_RED = visRgb(255, 60, 80);
const uint16_t VIS_PEAK = visRgb(255, 255, 255);

// Mirror wave: up and down from the middle row, colours sweep across
const int VIS_MIRROR_MID = 32;
const int VIS_MIRROR_MAX = 30;
const float VIS_HUE_SPEED = 40;      // degrees a second
const float VIS_HUE_STEP = 14;       // degrees between neighbouring bars
const float VIS_REFLECTION = 0.55f;  // the lower half is dimmer, like a reflection

// Screen while nobody is connected
const uint16_t VIS_HINT = visRgb(90, 140, 255);
const uint16_t VIS_HINT_DIM = visRgb(70, 74, 86);
const uint16_t VIS_BASELINE = visRgb(30, 70, 45);   // the flat line while connected but silent

// ---- the pop-up when music starts in another mode
const uint32_t VIS_PROMPT_AFTER_MS = 2000;    // sound must last this long first, so a door slam doesn't count
const uint32_t VIS_PROMPT_MS = 3000;          // how long it stays (BOOT = yes, wait = no)
const uint32_t VIS_PROMPT_REASK_MS = 30000;   // after it's ignored, ask again only after this much quiet
const uint16_t VIS_PROMPT_TEXT = visRgb(255, 255, 255);
const uint16_t VIS_PROMPT_ACCENT = visRgb(255, 79, 109);
const uint16_t VIS_PROMPT_BG = visRgb(10, 10, 16);
const int VIS_PROMPT_BAR_Y = 50, VIS_PROMPT_BAR_H = 4, VIS_PROMPT_BAR_W = 56;

// The built-in font: each character is 6x8 pixels at size 1
const int VIS_CHAR_W = 6;
const int VIS_CHAR_H = 8;
