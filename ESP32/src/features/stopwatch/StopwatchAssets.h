#pragma once
#include <stdint.h>

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

const uint32_t MS_PER_HUNDREDTH = 10;
const uint32_t MS_PER_SECOND = 1000;
const uint32_t MS_PER_MINUTE = 60 * MS_PER_SECOND;
const uint32_t MS_PER_HOUR = 60 * MS_PER_MINUTE;

// The built-in font each character is 6x8 pixels at size 1
const int CHAR_W = 6;
const int CHAR_H = 8;

const char *const TITLE = "STOPWATCH";
const int TITLE_Y = 3;
const int TITLE_SIZE = 1;

const int HOURS_Y = 14;
const int HOURS_SIZE = 1;

const int TIME_Y = 26;        // MM:SS
const int TIME_SIZE = 2;      // 12x16 pixels per character
const int HUNDREDTHS_Y = 48;  // .cc under it
const int HUNDREDTHS_SIZE = 1;

const uint16_t TITLE_COLOR = rgb(90, 140, 255);
const uint16_t RUNNING_COLOR = rgb(80, 255, 120);
const uint16_t PAUSED_COLOR = rgb(255, 170, 40);

// Very dim background in the state's color
const uint16_t RUNNING_TINT = rgb(0, 24, 8);
const uint16_t PAUSED_TINT = rgb(24, 16, 0);

// Ring around the edge: fills clockwise from the top middle, once a minute
const int RING_WIDTH = 1;
