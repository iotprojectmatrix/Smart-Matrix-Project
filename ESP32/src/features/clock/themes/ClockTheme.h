// The contract for every clock theme: one look for the clock. A theme only draws;
// the clock feature gives it the current time.
#pragma once
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <time.h>

class ClockTheme {
public:
  // When the theme starts (the screen is empty): draw what never changes, like a background
  virtual void begin(MatrixPanel_I2S_DMA *panel) {}
  // Called over and over with the current time: redraw what changed and return quickly.
  // A still theme redraws when the second changes; an animated one uses millis() for its frames.
  virtual void update(MatrixPanel_I2S_DMA *panel, const struct tm &now) = 0;
  // When them stops (another feature or theme) undo things like custom font
  virtual void end(MatrixPanel_I2S_DMA *panel) {}
  virtual ~ClockTheme() {}
};
