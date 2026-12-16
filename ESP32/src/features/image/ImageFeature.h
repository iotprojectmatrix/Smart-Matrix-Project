// Shows an image uploaded from the web page.
#pragma once
#include "../../Feature.h"
#include "ImageStore.h"

class ImageFeature : public Feature {
public:
  explicit ImageFeature(ImageStore &store) : store(store) {}
  const char *name() override { return "image"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override {}
  void setImage(const String &name) { image = name; }
  const String &shown() const { return image; }

private:
  ImageStore &store;
  String image;
};
