// Shows an image uploaded from the web page, or the chosen ones in turn as a slideshow, crossfading between them.
#pragma once
#include "../../Feature.h"
#include "ImageStore.h"

class ImageFeature : public Feature {
public:
  explicit ImageFeature(ImageStore &store) : store(store) {}
  const char *name() override { return "image"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override;
  void redraw(MatrixPanel_I2S_DMA *) override { paint(true); }
  void setImage(const String &name);
  void setSlideshow(bool on, int seconds, const String &picks);   // picks: "/cat/dog/"
  const String &shown() const { return image; }
  bool takeChanged();   // true once each time the slideshow moves on

private:
  static constexpr uint32_t FADE_MS = 300;
  void fadeTo(const String &name);
  void paint(bool all);
  ImageStore &store;
  MatrixPanel_I2S_DMA *panel = nullptr;
  String image, picks;
  uint16_t *from = nullptr, *to = nullptr;
  uint32_t since = 0, slideMs = 0;
  int level = 256;   // how far the panel is from "from" to "to", 0 to 256
  bool loaded = false, slideshow = false, changed = false;
};
