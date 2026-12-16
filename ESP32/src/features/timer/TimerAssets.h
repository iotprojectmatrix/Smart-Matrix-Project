// How the timer looks: positions, sizes and colors. Change the look here, not in TimerFeature.cpp.
// Every name starts with TIMER_ so it never clashes with another feature's assets.
#pragma once
#include <stdint.h>

constexpr uint16_t timerRgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

const uint32_t TIMER_MS_PER_SECOND = 1000;
const uint32_t TIMER_DEFAULT_SECONDS = 5 * 60;      // what it shows when first opened
const uint32_t TIMER_MAX_SECONDS = 10 * 3600 - 1;   // "of 9:59:59" is as wide as fits
const uint32_t TIMER_FLASH_MS = 500;                // TIME UP flashes on and off this often
const uint32_t TIMER_ALERT_MS = 5000;               // for this long, then it stays on without flashing

// The built-in font: each character is 6x8 pixels at size 1
const int TIMER_CHAR_W = 6;
const int TIMER_CHAR_H = 8;

const char *const TIMER_TITLE = "TIMER";
const int TIMER_TITLE_Y = 4;
const int TIMER_TITLE_SIZE = 1;

const int TIMER_HOURS_Y = 14;     // "1h" over the time, blank in the last hour
const int TIMER_HOURS_SIZE = 1;

const int TIMER_TIME_Y = 24;      // MM:SS
const int TIMER_TIME_SIZE = 2;    // 12x16 pixels per character
const int TIMER_TOTAL_Y = 47;     // "of 05:00" under it: the time it was set to
const int TIMER_TOTAL_SIZE = 1;

const int TIMER_UP_Y1 = 14;       // "TIME"
const int TIMER_UP_Y2 = 34;       // "UP"
const int TIMER_UP_SIZE = 2;

const uint16_t TIMER_TITLE_COLOR = timerRgb(90, 140, 255);
const uint16_t TIMER_RUNNING_COLOR = timerRgb(80, 255, 120);
const uint16_t TIMER_PAUSED_COLOR = timerRgb(255, 170, 40);
const uint16_t TIMER_UP_COLOR = timerRgb(255, 30, 30);
const uint16_t TIMER_UP_TEXT = timerRgb(255, 255, 255);

// Very dim background in the state's color
const uint16_t TIMER_RUNNING_TINT = timerRgb(0, 24, 8);
const uint16_t TIMER_PAUSED_TINT = timerRgb(24, 16, 0);
const uint16_t TIMER_BLACK = 0;
