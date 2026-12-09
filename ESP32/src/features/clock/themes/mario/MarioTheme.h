// Mario clock theme, adapted from Clockwise's Mario clockface (github.com/jnthas/cw-cf-0x01 by jnthas).
// The hour and the minute are written on two "?" blocks. When the minute changes, Mario jumps,
// hits the blocks with his head, and they show the new time.
// From 20:00 to 06:00 the same sprites are drawn through a night colour filter, with a moon and stars.
// The switch fades over about 2 seconds.
#pragma once
#include "../ClockTheme.h"

class MarioTheme : public ClockTheme {
public:
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update(MatrixPanel_I2S_DMA *panel, const struct tm &now) override;
  void end(MatrixPanel_I2S_DMA *panel) override;
  void jump() { jumpRequested = true; }

private:
  void drawScene(MatrixPanel_I2S_DMA *panel);
  bool coveredAt(int x, int y) const;
  void drawBlocks(MatrixPanel_I2S_DMA *panel);
  void stepMario(MatrixPanel_I2S_DMA *panel);
  void stepBlocks(MatrixPanel_I2S_DMA *panel);

  // Night
  uint16_t mix(uint16_t day, uint16_t night) const;   // between the two, by nightLevel
  uint16_t skyColor() const;
  uint16_t filter(uint16_t color) const;
  void drawSprite(MatrixPanel_I2S_DMA *panel, int x, int y, const uint16_t *bitmap, int w, int h);
  void drawMoon(MatrixPanel_I2S_DMA *panel);
  void drawStars(MatrixPanel_I2S_DMA *panel);
  uint16_t starColor(uint8_t i) const;
  void twinkle(MatrixPanel_I2S_DMA *panel);

  enum MarioState { STANDING, GOING_UP, GOING_DOWN };
  MarioState mario = STANDING;
  int marioY = 0;
  bool jumpRequested = false;

  bool bumping = false;   // the blocks are moving after a hit
  int blockY = 0;
  int blockDir = 0;       // -1 up, +1 down

  char hourText[4] = "";
  char minuteText[4] = "";
  char nextHour[4] = "";     // the new time, put on the blocks when Mario hits them
  char nextMinute[4] = "";
  int lastMinute = -1;    // -1: the time isn't on the blocks yet

  uint32_t lastMarioStep = 0;
  uint32_t lastBlockStep = 0;

  int nightLevel = -1;        // 0 is day, FADE_STEPS is night, in between is fading; -1: not drawn yet
  uint32_t lastFadeStep = 0;
  uint8_t tick = 0;           // counts twinkle steps
  uint32_t lastTwinkle = 0;
};
