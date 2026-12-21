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
  // The slideshow: once `seconds` have passed, the next picked GIF ("/cat/dog/") starts when this one ends
  void setSlideshow(bool on, int seconds, const String &picks);
  bool takeChanged();   // true once each time the slideshow moves on

private:
  bool openGif();
  void nextGif();

  ImageStore &store;
  String gif;
  AnimatedGIF *player = nullptr;
  uint32_t next = 0;
  bool slideshow = false;
  uint32_t slideMs = 5000;
  uint32_t since = 0;    // when this GIF started
  String picks = "/";
  bool moveOn = false;   // the GIF ended and its time is up: the next one comes after the last frame's delay
  bool changed = false;
};
