// Reminders: what one holds, when it rings, and how it looks. Change the look here, not in ReminderFeature.cpp.
// Every name starts with REMINDER_ so it never clashes with another feature's assets.
#pragma once
#include <stdint.h>

const int REMINDER_MAX = 10;
const int REMINDER_TEXT_CHARS = 40;   // the web page's limit

struct Reminder {
  char text[4 * REMINDER_TEXT_CHARS + 1];   // UTF-8: up to 4 bytes a character
  uint8_t hour, minute;
  uint8_t days;    // bit 0 Sunday ... bit 6 Saturday, like tm_wday. 0: once, then it's deleted
  uint8_t color;   // index in TEXT_COLORS (TextAssets.h), never Rainbow
};

// Saved to flash as it is
struct ReminderList {
  uint8_t count;
  Reminder items[REMINDER_MAX];
};

const uint8_t REMINDER_DEFAULT_COLOR = 5;          // Cyan: amber looks too much like Mario's "?" blocks
const uint32_t REMINDER_RING_MS = 30000;           // nobody answered: back to the feature it came from, and the dot stays
const uint32_t REMINDER_SNOOZE_MS = 5 * 60000;
const uint32_t REMINDER_BLINK_MS = 500;            // the bell blinks while it rings

const int REMINDER_TEXT_TOP = 14;   // the text is laid out below the bell, like the text feature does

// The bell, centred at the top. drawBitmap() format: 2 bytes a row, leftmost pixel in the top bit.
const int REMINDER_BELL_W = 11;
const int REMINDER_BELL_H = 10;
const int REMINDER_BELL_Y = 2;
const uint8_t REMINDER_BELL[] = {
  0b00000100, 0b00000000,
  0b00011111, 0b00000000,
  0b00111111, 0b10000000,
  0b00111111, 0b10000000,
  0b00111111, 0b10000000,
  0b00111111, 0b10000000,
  0b01111111, 0b11000000,
  0b11111111, 0b11100000,
  0b00000000, 0b00000000,
  0b00001110, 0b00000000,
};

// A missed reminder: a 2x2 dot in its color with a black border, pulsing, over every feature
const int REMINDER_DOT_X = 60;
const int REMINDER_DOT_Y = 2;
const uint32_t REMINDER_PULSE_MS = 1600;   // dim, bright, dim again
const int REMINDER_PULSE_MIN = 64;         // the dimmest, of 255
