// A countdown timer.
#pragma once
#include "../../Feature.h"

class TimerFeature : public Feature {
public:
  const char *name() override { return "timer"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;

private:
  MatrixPanel_I2S_DMA *panel = nullptr;
};
