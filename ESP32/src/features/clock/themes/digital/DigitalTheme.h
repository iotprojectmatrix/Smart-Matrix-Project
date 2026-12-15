#pragma once
#include "../ClockTheme.h"

class DigitalTheme : public ClockTheme {
public:
    explicit DigitalTheme(uint16_t color = 0x07FF) : color(color) {} // cyan by default

    void begin(MatrixPanel_I2S_DMA *panel) override;
    void update(MatrixPanel_I2S_DMA *panel, const struct tm &now) override;
    void end(MatrixPanel_I2S_DMA *panel) override;

private:
    void printCentered(MatrixPanel_I2S_DMA *panel, const char *text, int y, uint8_t size, uint16_t textColor);
    void makeDial();
    void drawSecondsDial(MatrixPanel_I2S_DMA *panel, int second);
    static uint16_t dimmed(uint16_t rgb565, uint8_t percent);

    uint16_t color;
    int lastSecond = -1;
    char lastDate[12] = "";
    char lastTime[8] = "";
    uint8_t dialX[64], dialY[64];   // the dial's pixels, clockwise from the top
    int dialCount = 0;
};
