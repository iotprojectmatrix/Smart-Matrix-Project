#include <algorithm>
#include <new>
#include <vector>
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

// Opens the GIF called `gif` in the player
bool GifFeature::openGif() {
  player->close();
  file.close();
  file = store.open(gif);
  return file && player->open("", openFile, closeFile, readFile, seekFile, drawLine);
}

void GifFeature::begin(MatrixPanel_I2S_DMA *panel) {
  target = panel;
  moveOn = false;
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
  if (!openGif()) {
    end();
    showText(panel, "NO GIF");
    return;
  }
  next = since = millis();
}

// The slideshow moves on to the next picked GIF after this one (the same player, so no new memory)
void GifFeature::nextGif() {
  since = millis();
  std::vector<String> names = store.list();
  names.erase(std::remove_if(names.begin(), names.end(), [this](const String &n) { return picks.indexOf("/" + n + "/") < 0; }),
              names.end());
  auto at = std::find(names.begin(), names.end(), gif);
  String following = names.empty() ? gif : at == names.end() || ++at == names.end() ? names[0] : *at;
  if (following == gif) {
    player->reset();   // nothing else to show: play it again
    return;
  }
  gif = following;
  changed = true;
  target->clearScreen();
  if (!openGif()) {
    end();
    showText(target, "NO GIF");
  }
}

void GifFeature::setSlideshow(bool on, int seconds, const String &chosen) {
  slideshow = on;
  slideMs = (uint32_t)seconds * 1000;
  picks = chosen;
  since = millis();
}

bool GifFeature::takeChanged() {
  bool was = changed;
  changed = false;
  return was;
}

void GifFeature::update() {
  if (!player || (int32_t)(millis() - next) < 0) return;
  if (moveOn) {   // the last frame has had its time
    moveOn = false;
    nextGif();
    if (!player) return;
  }
  int ms = 0;
  if (player->playFrame(false, &ms) < 1) {   // the GIF ended: the next one, or play it again
    if (slideshow && millis() - since >= slideMs) moveOn = true;
    else player->reset();
  }
  next += max(ms, 20);
  if ((int32_t)(millis() - next) > 0) next = millis();
}

void GifFeature::end() {
  if (player) player->close();
  delete player;
  player = nullptr;
  file.close();
}
