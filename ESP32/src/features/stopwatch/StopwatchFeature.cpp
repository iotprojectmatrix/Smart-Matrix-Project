#include <Arduino.h>
#include "StopwatchFeature.h"
#include "StopwatchAssets.h"

// Keeps its time while another mode is on: it opens paused at 00:00 only the first time
void StopwatchFeature::begin(MatrixPanel_I2S_DMA *p) {
    panel = p;
    shown = UINT32_MAX;
}

void StopwatchFeature::startStop() {
    if (running) countedMs = elapsedMs();
    else startedAt = millis();
    running = !running;
    shown = UINT32_MAX;   // repaint in the new colors
}

void StopwatchFeature::reset() {
    running = false;
    countedMs = 0;
    shown = UINT32_MAX;
}

uint16_t StopwatchFeature::color() { return running ? RUNNING_COLOR : PAUSED_COLOR; }
uint16_t StopwatchFeature::tint() { return running ? RUNNING_TINT : PAUSED_TINT; }

uint32_t StopwatchFeature::elapsedMs() {
    return running ? countedMs + (millis() - startedAt) : countedMs;
}

// The whole panel only when the colors change (start, pause, reset)
void StopwatchFeature::repaint() {
    panel->fillScreen(tint());
    panel->setTextSize(TITLE_SIZE);
    panel->setTextColor(TITLE_COLOR, tint());
    panel->setCursor((panel->width() - CHAR_W * TITLE_SIZE * strlen(TITLE)) / 2, TITLE_Y);
    panel->print(TITLE);
    shownHours = UINT32_MAX;
    ringShown = 0;
}

void StopwatchFeature::update() {
    uint32_t ms = elapsedMs();
    if (ms / MS_PER_HUNDREDTH == shown) return;   // nothing new to show
    if (shown == UINT32_MAX) repaint();
    shown = ms / MS_PER_HUNDREDTH;

    uint32_t hours = ms / MS_PER_HOUR;
    if (hours != shownHours) {   // a new hour clear the line inside the ring (blank in the first hour)
    shownHours = hours;
    panel->fillRect(RING_WIDTH, HOURS_Y, panel->width() - 2 * RING_WIDTH, CHAR_H * HOURS_SIZE, tint());
    }
    if (hours > 0) {
    char hoursText[8];
    snprintf(hoursText, sizeof(hoursText), "%luh", (unsigned long)hours);
    printCentered(hoursText, HOURS_Y, HOURS_SIZE);
    }

    char time[6], hundredths[4];
    snprintf(time, sizeof(time), "%02lu:%02lu", (unsigned long)(ms / MS_PER_MINUTE % 60), (unsigned long)(ms / MS_PER_SECOND % 60));
    snprintf(hundredths, sizeof(hundredths), ".%02lu", (unsigned long)(ms / MS_PER_HUNDREDTH % 100));
    printCentered(time, TIME_Y, TIME_SIZE);
    printCentered(hundredths, HUNDREDTHS_Y, HUNDREDTHS_SIZE);
    drawRing(ms);
}

// Lights or clears only the edge pixels that changed since last time
void StopwatchFeature::drawRing(uint32_t ms) {
    int length = 2 * panel->width() + 2 * panel->height() - 4;   // pixels around the edge
    int lit = ms % MS_PER_MINUTE * length / MS_PER_MINUTE + 1;
    int x, y;
    while (ringShown < lit) { edgePixel(ringShown++, x, y); panel->drawPixel(x, y, color()); }
    while (ringShown > lit) { edgePixel(--ringShown, x, y); panel->drawPixel(x, y, tint()); }   // a new minute
}

// The i-th pixel around the edge, clockwise from the top middle
void StopwatchFeature::edgePixel(int i, int &x, int &y) {
    int w = panel->width(), h = panel->height();
    i = (i + w / 2) % (2 * w + 2 * h - 4);
    if (i < w)                     { x = i;         y = 0; }          // top, left to right
    else if ((i -= w) < h - 1)     { x = w - 1;     y = i + 1; }      // right, downwards
    else if ((i -= h - 1) < w - 1) { x = w - 2 - i; y = h - 1; }      // bottom, right to left
    else { i -= w - 1;               x = 0;         y = h - 2 - i; }  // left, upwards
}

// Text with a background color draws over the old text, so nothing needs erasing
void StopwatchFeature::printCentered(const char *text, int y, int size) {
    int width = CHAR_W * size * strlen(text);
    panel->setTextSize(size);
    panel->setTextColor(color(), tint());
    panel->setCursor((panel->width() - width) / 2, y);
    panel->print(text);
    panel->setTextSize(1);   // leave the panel as other features expect it
}
