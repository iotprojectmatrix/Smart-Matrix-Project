#include <new>
#include "GifFeature.h"
#include "../../BoardStatus.h"

static File file;
static MatrixPanel_I2S_DMA *target;

static void *openFile(const char *, int32_t *size) {
  *size = file.size();
  return &file;
}

static void closeFile(void *) {}

static int32_t readFile(GIFFILE *g, uint8_t *buf, int32_t len) {
  int32_t n = file.read(buf, min(len, g->iSize - g->iPos));
  g->iPos = file.position();
  return n;
}

static int32_t seekFile(GIFFILE *g, int32_t pos) {
  file.seek(pos);
  return g->iPos = file.position();
}

static void drawLine(GIFDRAW *d) {
  const uint8_t *s = d->pPixels;
  int y = d->iY + d->y;
  for (int x = 0; x < d->iWidth; x++)
    if (!d->ucHasTransparency || s[x] != d->ucTransparent) target->drawPixel(d->iX + x, y, d->pPalette[s[x]]);
}

void GifFeature::begin(MatrixPanel_I2S_DMA *panel) {
  target = panel;
  file = store.open(gif);
  player = new (std::nothrow) AnimatedGIF;   // about 24 KB in one piece
  if (!player) {
    end();
    showText(panel, "NO MEMORY");
    boardStatusProblem("GIF not played: the board is low on memory (biggest free block " +
                       String(ESP.getMaxAllocHeap() / 1024) + " KB, the GIF player needs " +
                       String(sizeof(AnimatedGIF) / 1024) + " KB)");
    return;
  }
  player->begin(GIF_PALETTE_RGB565_LE);
  if (!file || !player->open("", openFile, closeFile, readFile, seekFile, drawLine)) {
    end();
    showText(panel, "NO GIF");
    return;
  }
  next = millis();
}

void GifFeature::update() {
  if (!player || (int32_t)(millis() - next) < 0) return;
  int ms = 0;
  if (player->playFrame(false, &ms) < 1) player->reset();
  next += max(ms, 20);
  if ((int32_t)(millis() - next) > 0) next = millis();
}

void GifFeature::end() {
  if (player) player->close();
  delete player;
  player = nullptr;
  file.close();
}
