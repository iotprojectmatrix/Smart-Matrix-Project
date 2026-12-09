// The hour, minute are writtien in the classic "?" blocks
// When time changes mario jumps and the time is updated
#pragma once
#include "../ClockTheme.h"

class MarioTheme : public ClockTheme {
public:
    void begin(MatrixPanel_I2S_DMA *panel) override;
    void update(MatrixPanel_I2S_DMA *panel, const struct tm &now) override;
    void end(MatrixPanel_I2S_DMA *panel) override;
    void jump() { jumpRequested = true; }

private:
    void drawBlocks(MatrixPanel_I2S_DMA *panel);
    void stepMario(MatrixPanel_I2S_DMA *panel);
    void stepBlocks(MatrixPanel_I2S_DMA *panel);

    enum MarioState { STANDING, GOING_UP, GOING_DOWN };
    MarioState mario = STANDING;
    int marioY = 0;
    bool jumpRequested = false;

    bool bumping = false;   // the blocks are moving after a hit
    int blockY = 0;
    int blockDir = 0;       // -1 up, +1 down

    char hourText[4] = "";
    char minuteText[4] = "";
    int lastMinute = -1;    // -1: the time isn't on the blocks yet

    uint32_t lastMarioStep = 0;
    uint32_t lastBlockStep = 0;
};
