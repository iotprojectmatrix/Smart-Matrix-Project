#include <Arduino.h>
#include "VisualizerFeature.h"
#include "BluetoothAudio.h"

void VisualizerFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  screen = SCREEN_NONE;   // draw everything on the first update()
}

void VisualizerFeature::setStyle(int style) {
  current = constrain(style, 0, VIS_STYLE_COUNT - 1);
  screen = SCREEN_NONE;
}

void VisualizerFeature::update() {
  if (!panel || millis() - lastFrame < VIS_FRAME_MS) return;
  lastFrame = millis();

  if (!BluetoothAudio::connected()) {
    if (screen != SCREEN_PAIR) showPairHint();
    return;
  }
  if (screen != SCREEN_BARS) {   // just connected, or a new style: start from a clean panel
    panel->fillScreen(0);
    screen = SCREEN_BARS;
  }

  float level[VIS_BANDS];
  BluetoothAudio::bands(level);
  for (int b = 0; b < VIS_BANDS; b++) {
    shown[b] = level[b] > shown[b] ? level[b] : max(0.0f, shown[b] - VIS_FALL);   // up at once, down slowly
    if (shown[b] >= peak[b]) { peak[b] = shown[b]; peakWait[b] = VIS_PEAK_HOLD; }
    else if (peakWait[b] > 0) peakWait[b]--;
    else peak[b] = max(0.0f, peak[b] - VIS_PEAK_FALL);
  }
  bool moving = false;
  for (int b = 0; b < VIS_BANDS; b++) moving |= shown[b] > 0;
  if (moving) huePhase = fmodf(huePhase + VIS_HUE_SPEED * VIS_FRAME_MS / 1000.0f, 360);   // silence: colours stop too
  drawFrame();
}

void VisualizerFeature::drawFrame() {
  switch (current) {
    case 0: drawBars(); break;
    case 1: drawMirror(); break;
    // case 2: the third style goes here
  }
}

// The panel library's fillRect() draws a whole column up to the top when the height is 0 (its loop counts down
// past 0), so empty rectangles are skipped here. A quiet bar in Mirror wave used to show as a tall line.
void VisualizerFeature::fill(int x, int y, int w, int h, uint16_t color) {
  if (w > 0 && h > 0) panel->fillRect(x, y, w, h, color);
}

// Each bar is drawn whole every frame, black above it, so no pixel is cleared and drawn again (no flicker)
void VisualizerFeature::drawBars() {
  int bottom = panel->height() - 1;
  int yellowAt = VIS_BARS_MAX * VIS_YELLOW_FROM, redAt = VIS_BARS_MAX * VIS_RED_FROM;
  for (int b = 0; b < VIS_BANDS; b++) {
    int x = b * (VIS_BAR_W + 1);
    int h = max(1, (int)(shown[b] * VIS_BARS_MAX));   // at least 1: a flat line while it's quiet
    int g = min(h, yellowAt), y = min(h, redAt) - g, r = h - g - y;
    fill(x, bottom - g + 1, VIS_BAR_W, g, VIS_GREEN);
    if (y > 0) fill(x, bottom - g - y + 1, VIS_BAR_W, y, VIS_YELLOW);
    if (r > 0) fill(x, bottom - h + 1, VIS_BAR_W, r, VIS_RED);
    fill(x, 0, VIS_BAR_W, bottom - h + 1, 0);
    int p = (int)(peak[b] * VIS_BARS_MAX);
    if (p > h) fill(x, bottom - p, VIS_BAR_W, 1, VIS_PEAK);
  }
}

// Bars grow up and down from the middle row, and the colours sweep across while there's sound
void VisualizerFeature::drawMirror() {
  for (int b = 0; b < VIS_BANDS; b++) {
    int x = b * (VIS_BAR_W + 1);
    int h = (int)(shown[b] * VIS_MIRROR_MAX);
    float deg = b * VIS_HUE_STEP + huePhase;
    uint16_t top = hue(deg, 1), low = hue(deg, VIS_REFLECTION);
    fill(x, 0, VIS_BAR_W, VIS_MIRROR_MID - h, 0);
    fill(x, VIS_MIRROR_MID - h, VIS_BAR_W, h + 1, top);
    fill(x, VIS_MIRROR_MID + 1, VIS_BAR_W, h, low);
    fill(x, VIS_MIRROR_MID + 1 + h, VIS_BAR_W, panel->height() - VIS_MIRROR_MID - 1 - h, 0);
  }
}

void VisualizerFeature::showPairHint() {
  screen = SCREEN_PAIR;
  for (int b = 0; b < VIS_BANDS; b++) shown[b] = peak[b] = 0;
  panel->fillScreen(0);
  panel->setFont(nullptr);
  panel->setTextSize(1);
  printCentered("PAIR WITH", 14, VIS_HINT_DIM);
  printCentered("Smart", 28, VIS_HINT);
  printCentered("Matrix", 38, VIS_HINT);
  printCentered("Bluetooth", 52, VIS_HINT_DIM);
}

void VisualizerFeature::printCentered(const char *text, int y, uint16_t color) {
  panel->setTextColor(color);
  panel->setCursor((panel->width() - VIS_CHAR_W * (int)strlen(text)) / 2, y);
  panel->print(text);
}

// A colour around the colour wheel, at a brightness from 0 to 1
uint16_t VisualizerFeature::hue(float degrees, float brightness) {
  float h = fmodf(degrees, 360) / 60, x = 1 - fabsf(fmodf(h, 2) - 1), r = 0, g = 0, b = 0;
  switch ((int)h) {
    case 0: r = 1; g = x; break;
    case 1: r = x; g = 1; break;
    case 2: g = 1; b = x; break;
    case 3: g = x; b = 1; break;
    case 4: r = x; b = 1; break;
    default: r = 1; b = x; break;
  }
  return visRgb(r * 255 * brightness, g * 255 * brightness, b * 255 * brightness);
}

// ---------------------------------------------------------------- the pop-up

void MusicPrompt::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  startedAt = millis();
  panel->fillScreen(VIS_PROMPT_BG);
  panel->setFont(nullptr);
  panel->setTextSize(2);
  panel->setTextColor(VIS_PROMPT_ACCENT);
  panel->setCursor((panel->width() - VIS_CHAR_W * 2 * 5) / 2, 8);
  panel->print("MUSIC");
  panel->setTextSize(1);
  panel->setTextColor(VIS_PROMPT_TEXT);
  panel->setCursor((panel->width() - VIS_CHAR_W * 10) / 2, 32);
  panel->print("BOOT: SHOW");
  barShown = VIS_PROMPT_BAR_W;
  panel->fillRect((panel->width() - VIS_PROMPT_BAR_W) / 2, VIS_PROMPT_BAR_Y, barShown, VIS_PROMPT_BAR_H, VIS_PROMPT_ACCENT);
}

// The bar empties from the right as the seconds run out: only the pixels that go dark are drawn
void MusicPrompt::update() {
  if (!panel) return;
  uint32_t gone = min(millis() - startedAt, VIS_PROMPT_MS);
  int width = VIS_PROMPT_BAR_W - (int)(gone * VIS_PROMPT_BAR_W / VIS_PROMPT_MS);
  if (width >= barShown) return;
  int left = (panel->width() - VIS_PROMPT_BAR_W) / 2;
  panel->fillRect(left + width, VIS_PROMPT_BAR_Y, barShown - width, VIS_PROMPT_BAR_H, VIS_PROMPT_BG);
  barShown = width;
}
