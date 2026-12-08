#include <Arduino.h>
#include "TimerFeature.h"

void TimerFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  showName(panel);   // placeholder until this feature is written
}

void TimerFeature::update() {
  // One small step at a time: check millis() to see if it's time, draw, return. No delay().
}
