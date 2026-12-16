#include "ImageFeature.h"

void ImageFeature::begin(MatrixPanel_I2S_DMA *panel) {
  uint16_t *pixels = (uint16_t *)malloc(ImageStore::BYTES);
  if (pixels && store.load(image, pixels)) panel->drawRGBBitmap(0, 0, pixels, ImageStore::SIZE, ImageStore::SIZE);
  else showText(panel, "NO IMAGE");
  free(pixels);
}
