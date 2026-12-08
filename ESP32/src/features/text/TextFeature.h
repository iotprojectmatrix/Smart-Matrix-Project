// Shows custom text, scrolling when it doesn't fit.
#pragma once
#include "../../Feature.h"

class TextFeature : public Feature {
public:
  const char *name() override { return "text"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;

private:
  MatrixPanel_I2S_DMA *panel = nullptr;
};
