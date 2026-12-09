// The clock feature: reads the time from a ClockSource and lets a ClockTheme draw it.
// ESP32.ino chooses the source and the theme.
#pragma once
#include "../../Feature.h"
#include "sources/ClockSource.h"
#include "themes/ClockTheme.h"

class ClockFeature : public Feature {
public:
  ClockFeature(ClockSource *source, ClockTheme *theme) : source(source), theme(theme) {}
  const char *name() override { return "clock"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override { if (panel) theme->end(panel); panel = nullptr; }

  void setSource(ClockSource *newSource);
  void setTheme(ClockTheme *newTheme);

private:
  void printSource();

  MatrixPanel_I2S_DMA *panel = nullptr;   // nullptr while another feature runs
  ClockSource *source;                    // nullptr: no time source yet
  ClockTheme *theme;
  struct tm now = {};
  bool hasTime = false;
  bool showingNoTime = false;
  uint32_t lastRead = 0;
};
