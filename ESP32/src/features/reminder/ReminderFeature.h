// Shows a reminder that pops up at its set time.
#pragma once
#include "../../Feature.h"

class ReminderFeature : public Feature {
public:
  const char *name() override { return "reminder"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;

private:
  MatrixPanel_I2S_DMA *panel = nullptr;
};
