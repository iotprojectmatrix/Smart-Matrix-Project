#include <Arduino.h>
#include "GifFeature.h"

void GifFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  showName(panel);   // placeholder until this feature is written
}

void GifFeature::update() {
  // One small step at a time: check millis() to see if it's time, draw, return. No delay().
}
