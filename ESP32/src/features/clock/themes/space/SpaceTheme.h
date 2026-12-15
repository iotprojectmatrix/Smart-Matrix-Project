#pragma once
#include "../ClockTheme.h"
#include "SpaceAssets.h"

class SpaceTheme : public ClockTheme {
public:
    void begin(MatrixPanel_I2S_DMA *panel) override;
    void update(MatrixPanel_I2S_DMA *panel, const struct tm &now) override;
    void end(MatrixPanel_I2S_DMA *panel) override;
    void setNightPreview(bool on) { nightPreview = on; }
    void sendComet() { cometRequested = true; }

private:
    void makeBackground();   // space, glow and sun only remade when fade
    uint16_t dayColor(int x, int y);
    uint16_t nightColor(int x, int y);

    // draw every frame back to front
    void drawStars(uint32_t ms);
    void drawComets(uint32_t ms);
    void launchComet(uint32_t ms);
    void drawPlanet(uint32_t ms);
    void drawRing(bool front);
    void drawDate(const struct tm &now);
    void drawTime(const struct tm &now, uint32_t ms);
    void drawSparks(uint32_t ms);

    void addLight(int x, int y, uint16_t color, int percent);
    uint16_t dayToNight(uint16_t day, uint16_t night);

    GFXcanvas16 *frame = nullptr;       // the frame being put together
    uint16_t *background = nullptr;     // the background

    bool nightPreview = false;
    int nightLevel = -1;        // 0 is day, FADE_STEPS is night, in between is fading -1 not started
    uint32_t lastFadeStep = 0;
    uint32_t lastFrame = 0;

    char digits[8] = "";        // the time shown "2001" for 20:01
    uint32_t changedAt[4] = {0, 0, 0, 0};

    struct Spark {
        float x, y;
        float vx, vy;
        uint32_t born;
        bool alive;
    };
    Spark sparks[40];

    struct Comet {
        float x, y;      // where it starts
        float vx, vy;    // px per ms
        uint32_t born;
        uint16_t life;   // ms
        uint8_t tail;    // px
        bool alive;
    };
    Comet comets[COMET_COUNT];
    bool cometRequested = false;
    uint32_t nextComet = 0;
};
