#pragma once
#include "../../Feature.h"

class StopwatchFeature : public Feature {
public:
    const char *name() override { return "stopwatch"; }
    void begin(MatrixPanel_I2S_DMA *panel) override;
    void update() override;
    void end() override { panel = nullptr; }
    void redraw(MatrixPanel_I2S_DMA *) override { shown = UINT32_MAX; }   // begin() would restart it

    void startStop();   // for a button: pause, or carry on
    void reset();       // back to 00:00.00, paused

private:
    uint32_t elapsedMs();
    void repaint();
    void drawRing(uint32_t ms);
    void edgePixel(int i, int &x, int &y);
    void printCentered(const char *text, int y, int size);
    uint16_t color();   // text and ring
    uint16_t tint();    // background

    MatrixPanel_I2S_DMA *panel = nullptr;
    bool running = false;
    uint32_t startedAt = 0;          // millis() when it last started
    uint32_t countedMs = 0;          // time counted before that
    uint32_t shown = UINT32_MAX;       // hundredths on the panel now; UINT32_MAX = repaint everything
    uint32_t shownHours = UINT32_MAX;  // hours on the panel now
    int ringShown = 0;                 // edge pixels lit now
};
