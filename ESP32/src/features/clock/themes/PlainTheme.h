// A plain placeholder theme: the time as HH:MM:SS text in the middle of the panel.
#pragma once
#include "ClockTheme.h"

class PlainTheme : public ClockTheme {
public:
  void begin(MatrixPanel_I2S_DMA *panel) override { lastSecond = -1; }
  void update(MatrixPanel_I2S_DMA *panel, const struct tm &now) override;

private:
  int lastSecond = -1;
};
