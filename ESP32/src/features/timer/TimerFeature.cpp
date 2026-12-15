#include <Arduino.h>
#include "TimerFeature.h"
#include "TimerAssets.h"

void TimerFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  if (durationMs == 0) setSeconds(TIMER_DEFAULT_SECONDS);   // only the first time: keep a running timer
  dirty = true;
}

void TimerFeature::setSeconds(uint32_t seconds) {
  seconds = constrain(seconds, 1u, TIMER_MAX_SECONDS);
  durationMs = seconds * TIMER_MS_PER_SECOND;
  reset();
}

void TimerFeature::startStop() {
  if (done) reset();   // after TIME UP, start counts the same time again
  if (running) countedMs = elapsedMs();
  else startedAt = millis();
  running = !running;
  dirty = true;   // repaint in the new colors
}

void TimerFeature::reset() {
  running = false;
  done = false;
  countedMs = 0;
  dirty = true;
}

uint32_t TimerFeature::elapsedMs() {
  return running ? countedMs + (millis() - startedAt) : countedMs;
}

// Never below zero: the times are unsigned, so duration - elapsed would wrap to about 4 billion
uint32_t TimerFeature::remainingMs() {
  uint32_t elapsed = elapsedMs();
  return elapsed >= durationMs ? 0 : durationMs - elapsed;
}

void TimerFeature::checkDone() {
  if (done || remainingMs() > 0) return;
  done = true;
  timeUpNews = true;
  doneAt = millis();
  running = false;
  countedMs = durationMs;
  flashOn = false;
  flashAt = 0;
  dirty = true;
  Serial.println("Timer: time up");
}

bool TimerFeature::takeTimeUp() {
  if (running) checkDone();   // a paused timer can't reach zero on its own (and at power-on nothing runs)
  bool news = timeUpNews;
  timeUpNews = false;
  return news;
}

bool TimerFeature::flashing() {
  return done && millis() - doneAt < TIMER_ALERT_MS;
}

uint16_t TimerFeature::color() { return running ? TIMER_RUNNING_COLOR : TIMER_PAUSED_COLOR; }
uint16_t TimerFeature::tint() { return running ? TIMER_RUNNING_TINT : TIMER_PAUSED_TINT; }

void TimerFeature::update() {
  checkDone();   // while another feature is on the panel, loop() checks through takeTimeUp()
  if (!panel) return;

  if (done) {   // flash TIME UP, one change every TIMER_FLASH_MS, then leave it on
    bool flash = flashing();
    if (!dirty && (flash ? millis() - flashAt < TIMER_FLASH_MS : !flashOn)) return;
    dirty = false;
    flashAt = millis();
    flashOn = flash && !flashOn;
    drawTimeUp(flashOn);
    return;
  }

  uint32_t remaining = remainingMs();
  uint32_t seconds = (remaining + TIMER_MS_PER_SECOND - 1) / TIMER_MS_PER_SECOND;   // round up: 00:01 until it's really 0
  if (dirty) repaint();
  if (seconds != shownSeconds) drawTime(seconds);
  drawRing(remaining);
}

// The whole panel, only when the state changes (start, pause, reset, new time)
void TimerFeature::repaint() {
  dirty = false;
  panel->setFont(nullptr);   // another feature may have left its own font
  panel->fillScreen(tint());
  printCentered(TIMER_TITLE, TIMER_TITLE_Y, TIMER_TITLE_SIZE, TIMER_TITLE_COLOR, tint());

  unsigned long total = durationMs / TIMER_MS_PER_SECOND;
  char text[16];
  if (total >= 3600) snprintf(text, sizeof(text), "of %lu:%02lu:%02lu", total / 3600, total / 60 % 60, total % 60);
  else snprintf(text, sizeof(text), "of %02lu:%02lu", total / 60, total % 60);
  printCentered(text, TIMER_TOTAL_Y, TIMER_TOTAL_SIZE, color(), tint());

  shownSeconds = UINT32_MAX;
  shownHours = UINT32_MAX;
  ringShown = 0;
}

void TimerFeature::drawTime(uint32_t seconds) {
  shownSeconds = seconds;
  char text[16];
  uint32_t hours = seconds / 3600;
  if (hours != shownHours) {
    shownHours = hours;
    panel->fillRect(1, TIMER_HOURS_Y, panel->width() - 2, TIMER_CHAR_H * TIMER_HOURS_SIZE, tint());
    if (hours > 0) {
      snprintf(text, sizeof(text), "%luh", (unsigned long)hours);
      printCentered(text, TIMER_HOURS_Y, TIMER_HOURS_SIZE, color(), tint());
    }
  }
  snprintf(text, sizeof(text), "%02lu:%02lu", (unsigned long)(seconds / 60 % 60), (unsigned long)(seconds % 60));
  printCentered(text, TIMER_TIME_Y, TIMER_TIME_SIZE, color(), tint());
}

// Full ring at the start, shrinking to nothing at zero. Changes only the pixels that differ.
void TimerFeature::drawRing(uint32_t remaining) {
  int length = 2 * panel->width() + 2 * panel->height() - 4;   // pixels around the edge
  int lit = (int)(((uint64_t)remaining * length + durationMs - 1) / durationMs);   // round up: one pixel until 0
  int x, y;
  while (ringShown < lit) { edgePixel(ringShown++, x, y); panel->drawPixel(x, y, color()); }
  while (ringShown > lit) { edgePixel(--ringShown, x, y); panel->drawPixel(x, y, tint()); }
}

void TimerFeature::drawTimeUp(bool on) {
  uint16_t bg = on ? TIMER_UP_COLOR : TIMER_BLACK;
  uint16_t fg = on ? TIMER_UP_TEXT : TIMER_UP_COLOR;
  panel->setFont(nullptr);
  panel->fillScreen(bg);
  printCentered("TIME", TIMER_UP_Y1, TIMER_UP_SIZE, fg, bg);
  printCentered("UP", TIMER_UP_Y2, TIMER_UP_SIZE, fg, bg);
}

// The i-th pixel around the edge, clockwise from the top middle (same as the stopwatch)
void TimerFeature::edgePixel(int i, int &x, int &y) {
  int w = panel->width(), h = panel->height();
  i = (i + w / 2) % (2 * w + 2 * h - 4);
  if (i < w)                     { x = i;         y = 0; }          // top, left to right
  else if ((i -= w) < h - 1)     { x = w - 1;     y = i + 1; }      // right, downwards
  else if ((i -= h - 1) < w - 1) { x = w - 2 - i; y = h - 1; }      // bottom, right to left
  else { i -= w - 1;               x = 0;         y = h - 2 - i; }  // left, upwards
}

// Text with a background color draws over the old text, so nothing needs erasing
void TimerFeature::printCentered(const char *text, int y, int size, uint16_t fg, uint16_t bg) {
  int width = TIMER_CHAR_W * size * strlen(text);
  panel->setTextSize(size);
  panel->setTextColor(fg, bg);
  panel->setCursor((panel->width() - width) / 2, y);
  panel->print(text);
  panel->setTextSize(1);   // leave the panel as other features expect it
}
