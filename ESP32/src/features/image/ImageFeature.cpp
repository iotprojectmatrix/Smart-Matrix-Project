#include "ImageFeature.h"
#include <algorithm>

static const int PIXELS = ImageStore::SIZE * ImageStore::SIZE;

void ImageFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  from = (uint16_t *)malloc(2 * ImageStore::BYTES);
  to = from ? from + PIXELS : nullptr;
  loaded = false;
  fadeTo(image);
}

void ImageFeature::end() {
  free(std::min(from, to));
  from = to = nullptr;
  panel = nullptr;
}

void ImageFeature::setImage(const String &name) {
  if (panel) fadeTo(name);
  else image = name;
}

void ImageFeature::setSlideshow(bool on, int seconds, const String &chosen) {
  slideshow = on;
  slideMs = seconds * 1000;
  picks = chosen;
}

bool ImageFeature::takeChanged() {
  bool was = changed;
  changed = false;
  return was;
}

// The panel shows NO IMAGE or black when nothing was loaded: then the fade starts from black
void ImageFeature::fadeTo(const String &name) {
  image = name;
  bool was = loaded;
  std::swap(from, to);
  loaded = to && store.load(name, to);
  level = loaded ? 0 : 256;
  since = millis();
  if (was && loaded) return;
  panel->clearScreen();
  if (loaded) memset(from, 0, ImageStore::BYTES);
  else showText(panel, "NO IMAGE");
}

void ImageFeature::paint(bool all) {
  if (!loaded) return showText(panel, "NO IMAGE");
  for (int i = 0; i < PIXELS; i++) {
    if (!all && from[i] == to[i]) continue;
    uint8_t r0, g0, b0, r1, g1, b1;
    MatrixPanel_I2S_DMA::color565to888(from[i], r0, g0, b0);
    MatrixPanel_I2S_DMA::color565to888(to[i], r1, g1, b1);
    panel->drawPixelRGB888(i % ImageStore::SIZE, i / ImageStore::SIZE, r0 + ((r1 - r0) * level >> 8),
                           g0 + ((g1 - g0) * level >> 8), b0 + ((b1 - b0) * level >> 8));
  }
}

void ImageFeature::update() {
  uint32_t t = millis() - since;
  if (level < 256) {
    int x = std::min(t, FADE_MS) * 256 / FADE_MS;
    level = x * x * (768 - 2 * x) >> 16;   // smoothstep: eases in and out
    paint(false);
    if (level == 256) since = millis();
    return;
  }
  if (!slideshow || t < slideMs) return;
  since = millis();
  std::vector<String> names = store.list();
  names.erase(std::remove_if(names.begin(), names.end(), [this](const String &n) { return picks.indexOf("/" + n + "/") < 0; }),
              names.end());
  if (names.empty()) return;
  auto at = std::find(names.begin(), names.end(), image);
  const String &next = at == names.end() || ++at == names.end() ? names[0] : *at;
  if (next == image) return;
  fadeTo(next);
  changed = true;
}
