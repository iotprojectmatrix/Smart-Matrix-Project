// A stopwatch.
#pragma once
#include "../../Feature.h"

class StopwatchFeature : public Feature {
public:
  const char *name() override { return "stopwatch"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;

private:
  MatrixPanel_I2S_DMA *panel = nullptr;
};
