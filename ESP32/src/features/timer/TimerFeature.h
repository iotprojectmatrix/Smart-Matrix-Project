// A countdown timer. Set it from the web page, start it, and at zero it flashes TIME UP.
// It keeps counting while another feature is on the panel, and loop() brings it back at zero.
#pragma once
#include "../../Feature.h"

class TimerFeature : public Feature {
public:
  const char *name() override { return "timer"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override { panel = nullptr; }

  void setSeconds(uint32_t seconds);   // new time, paused, ready to start
  void addMinutes(int minutes);        // +1 / -1 min, also while running
  void startStop();                    // start, pause, or carry on. After TIME UP: start again
  void reset();                        // back to the time it was set to, paused
  bool takeTimeUp();                   // call from loop() whatever is on the panel: true once, when it reaches zero
  bool flashing();                     // TIME UP is still flashing (the first TIMER_ALERT_MS after zero)
  bool alerting() override { return flashing(); }

private:
  uint32_t elapsedMs();
  uint32_t remainingMs();
  void checkDone();
  void repaint();
  void drawTime(uint32_t seconds);
  void drawRing(uint32_t remaining);
  void drawTimeUp(bool on);
  void edgePixel(int i, int &x, int &y);
  void printCentered(const char *text, int y, int size, uint16_t fg, uint16_t bg);
  uint16_t color();   // text and ring
  uint16_t tint();    // background

  MatrixPanel_I2S_DMA *panel = nullptr;
  uint32_t chosenMs = 0;      // the time it was set to
  uint32_t durationMs = 0;    // this run: the time it was set to, +/- minutes
  bool running = false;
  bool done = false;          // reached zero: showing TIME UP
  bool timeUpNews = false;    // reached zero, and loop() hasn't been told yet
  uint32_t doneAt = 0;        // millis() when it reached zero
  uint32_t startedAt = 0;     // millis() when it last started
  uint32_t countedMs = 0;     // time counted before that

  bool dirty = true;                 // repaint everything on the next update()
  uint32_t shownSeconds = UINT32_MAX;
  int ringShown = 0;                 // edge pixels lit now
  bool flashOn = false;
  uint32_t flashAt = 0;              // millis() of the last flash change
};
