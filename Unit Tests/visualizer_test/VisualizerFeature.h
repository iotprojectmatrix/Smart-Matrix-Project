// Sound visualizer: bars that move with the music a phone or laptop plays over Bluetooth (BluetoothAudio).
// Styles are picked on the web page. With no sound the bars settle and stop; with nobody connected it shows
// how to pair.
#pragma once
#include "../../ESP32/src/Feature.h"
#include "VisualizerAssets.h"

class VisualizerFeature : public Feature {
public:
  const char *name() override { return "visualizer"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override { panel = nullptr; }
  void redraw(MatrixPanel_I2S_DMA *p) override { panel = p; screen = SCREEN_NONE; }

  void setStyle(int style);   // index in VIS_STYLE_LABELS
  int style() { return current; }

private:
  enum Screen { SCREEN_NONE, SCREEN_PAIR, SCREEN_BARS };
  void showPairHint();
  void drawFrame();
  void drawBars();
  void drawMirror();
  void fill(int x, int y, int w, int h, uint16_t color);   // skips empty rectangles
  void printCentered(const char *text, int y, uint16_t color);
  uint16_t hue(float degrees, float brightness);

  MatrixPanel_I2S_DMA *panel = nullptr;
  int current = 0;
  Screen screen = SCREEN_NONE;
  uint32_t lastFrame = 0;
  float shown[VIS_BANDS] = {};   // bar heights now, 0..1
  float peak[VIS_BANDS] = {};
  int peakWait[VIS_BANDS] = {};
  float huePhase = 0;             // mirror colours, in degrees
};

// The pop-up when music starts while another mode is on: "MUSIC / BOOT: SHOW" and a bar that empties.
// It's an alert: loop() keeps it on the panel while alerting(), then goes back. BOOT meanwhile opens the visualizer.
class MusicPrompt : public Feature {
public:
  const char *name() override { return "music prompt"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override { panel = nullptr; }
  bool alerting() override { return millis() - startedAt < VIS_PROMPT_MS; }

private:
  MatrixPanel_I2S_DMA *panel = nullptr;
  uint32_t startedAt = 0;
  int barShown = 0;
};
