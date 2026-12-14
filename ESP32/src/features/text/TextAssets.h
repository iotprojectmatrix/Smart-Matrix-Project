// How the text looks and moves: sizes, colors, speeds. Change the look here, not in TextFeature.cpp.
// Every name starts with TEXT_ so it never clashes with another feature's assets.
#pragma once
#include <stdint.h>

const char *const TEXT_DEFAULT = "Hello!";   // shown until someone sends text from the web page
const int TEXT_MAX_CHARS = 200;              // longer text is cut here

// The built-in 5x7 font, drawn proportionally: each letter is as wide as its ink, then a gap.
// A size scales it: {2, 3} draws each font pixel as a block 2 wide and 3 tall.
struct TextSize { uint8_t x, y; };

// Sizes to try, biggest first. The text is drawn still, centred, at the first size where every word
// fits on a line and every line fits on the panel. If none fits, it scrolls at TEXT_SCROLL_SIZE.
const TextSize TEXT_SIZES[] = {{4, 4}, {3, 3}, {2, 3}, {2, 2}, {1, 2}, {1, 1}};
const TextSize TEXT_SCROLL_SIZE = {2, 3};

const int TEXT_MARGIN = 1;        // empty columns kept at the left and right edges
const int TEXT_LETTER_GAP = 1;    // empty columns after each letter (times the size)
const int TEXT_SPACE = 2;         // width of a space, on top of the letter gaps (times the size)

// Scrolling: one line moving right to left, round and round
const int TEXT_SCROLL_GAP = 24;          // empty pixels between the end of the text and its next start
const uint32_t TEXT_PAUSE_MS = 1500;     // each time round, the start of the text waits this long at the left

struct TextSpeed { const char *name; uint8_t pixelsPerSecond; };
const TextSpeed TEXT_SPEEDS[] = {{"Slow", 20}, {"Normal", 32}, {"Fast", 50}};
const int TEXT_SPEED_COUNT = sizeof(TEXT_SPEEDS) / sizeof(TEXT_SPEEDS[0]);
const int TEXT_DEFAULT_SPEED = 1;

// Colors, in the order the web page shows them. Rainbow is the last one.
struct TextColor { const char *name; uint8_t r, g, b; };
const TextColor TEXT_COLORS[] = {
  {"White", 255, 255, 255}, {"Red", 255, 30, 30}, {"Orange", 255, 110, 0}, {"Yellow", 255, 210, 0},
  {"Green", 40, 255, 60}, {"Cyan", 0, 220, 255}, {"Blue", 40, 80, 255}, {"Purple", 170, 60, 255},
  {"Pink", 255, 60, 170}, {"Rainbow", 0, 0, 0}};
const int TEXT_COLOR_COUNT = sizeof(TEXT_COLORS) / sizeof(TEXT_COLORS[0]);
const int TEXT_RAINBOW = TEXT_COLOR_COUNT - 1;
const int TEXT_DEFAULT_COLOR = 0;

const uint32_t TEXT_RAINBOW_MS = 4000;    // the colors take this long to move once across the rainbow
const int TEXT_RAINBOW_WIDTH = 96;        // pixels from red back to red
const uint32_t TEXT_FRAME_MS = 40;        // rainbow text that stands still is repainted this often
