// Shows uploaded images: one picture, or several as a slideshow.
#pragma once
#include "../../Feature.h"

class ImageFeature : public Feature {
public:
  const char *name() override { return "image"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;

private:
  MatrixPanel_I2S_DMA *panel = nullptr;
};
