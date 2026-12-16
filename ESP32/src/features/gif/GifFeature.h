// Plays an animated GIF uploaded from the web page.
#pragma once
#include <AnimatedGIF.h>
#include "../../Feature.h"
#include "../image/ImageStore.h"

class GifFeature : public Feature {
public:
  explicit GifFeature(ImageStore &store) : store(store) {}
  const char *name() override { return "gif"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override;
  void setGif(const String &name) { gif = name; }
  const String &shown() const { return gif; }

private:
  ImageStore &store;
  String gif;
  AnimatedGIF *player = nullptr;
  uint32_t next = 0;
};
