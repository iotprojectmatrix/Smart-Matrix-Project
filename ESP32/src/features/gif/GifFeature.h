// Plays an uploaded animated GIF.
#pragma once
#include "../../Feature.h"

class GifFeature : public Feature {
public:
  const char *name() override { return "gif"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;

private:
  MatrixPanel_I2S_DMA *panel = nullptr;
};
