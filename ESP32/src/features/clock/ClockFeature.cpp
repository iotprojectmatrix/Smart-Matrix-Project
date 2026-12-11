#include <Arduino.h>
#include "ClockFeature.h"

#define READ_EVERY_MS 100   // how often to ask the source for the time

// Says in the Serial Monitor which clock gives the time
void ClockFeature::printSource() {
  Serial.printf("Clock: time from %s\n", source ? source->name() : "nowhere (no time source set)");
}

void ClockFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  lastRead = 0;
  hasTime = false;
  showingNoTime = false;
  printSource();
  theme->begin(panel);
}

void ClockFeature::setSource(ClockSource *newSource) {
  if (newSource == source) return;
  source = newSource;
  printSource();
  lastRead = 0;   // read the new source right away
}

void ClockFeature::setTheme(ClockTheme *newTheme) {
  if (newTheme == theme) return;
  if (panel) theme->end(panel); // free old theme
  theme = newTheme;
  if (!panel) return;   // the clock isn't running: begin() starts the theme later
  panel->clearScreen();
  theme->begin(panel);
}

void ClockFeature::update() {
  if (millis() - lastRead >= READ_EVERY_MS) {
    lastRead = millis();
    hasTime = source && source->getTime(now);   // no source yet: no time
  }

  if (!hasTime) {
    if (!showingNoTime) {
      showingNoTime = true;
      panel->clearScreen();
      showText(panel, "NO TIME");
      if (source) Serial.printf("Clock: no time yet from %s\n", source->name());
    }
    return;
  }
  if (showingNoTime) {   // the time is back: start the theme again
    showingNoTime = false;
    Serial.printf("Clock: got the time from %s\n", source->name());
    panel->clearScreen();
    theme->begin(panel);
  }
  theme->update(panel, now);
}
