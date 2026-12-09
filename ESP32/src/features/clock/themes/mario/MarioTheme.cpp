#include <Arduino.h>
#include "MarioTheme.h"
#include "MarioAssets.h"
#include "MarioFont.h"

// Positions and speeds, the same as in the original clockface
static const int GROUND_Y = 56;        // top of the ground row (the ground tiles are 8x8)
static const int MARIO_X = 23;
static const int MARIO_START_Y = 40;   // standing on the ground: 40 + 16 = 56
static const int MARIO_STEP = 3;       // pixels per step of the jump
static const int MARIO_STEP_MS = 50;
static const int JUMP_HEIGHT = 14;
static const int BLOCK_START_Y = 8;
static const int HOUR_X = 13;
static const int MINUTE_X = 32;
static const int BLOCK_STEP = 2;       // pixels per step of the bump
static const int BLOCK_STEP_MS = 60;
static const int BUMP_HEIGHT = 4;

void MarioTheme::begin(MatrixPanel_I2S_DMA *panel) {
  // Start from scratch every time: begin() runs again after every feature switch
  mario = STANDING;
  marioY = MARIO_START_Y;
  jumpRequested = false;
  bumping = false;
  blockY = BLOCK_START_Y;
  hourText[0] = minuteText[0] = '\0';
  lastMinute = -1;
  lastMarioStep = lastBlockStep = 0;

  panel->setFont(&Super_Mario_Bros__24pt7b);
  panel->setTextSize(1);
  panel->setTextWrap(false);

  // The scene that never changes
  panel->fillScreen(SKY_COLOR);
  for (int x = 0; x < panel->width(); x += 8) panel->drawRGBBitmap(x, GROUND_Y, GROUND, 8, 8);
  panel->drawRGBBitmap(43, 47, BUSH, 21, 9);
  panel->drawRGBBitmap(0, 34, HILL, 20, 22);
  panel->drawRGBBitmap(0, 21, CLOUD1, 13, 12);
  panel->drawRGBBitmap(51, 7, CLOUD2, 13, 12);

  drawBlocks(panel);   // empty until update() gets the time
  panel->drawRGBBitmap(MARIO_X, marioY, MARIO_IDLE, MARIO_IDLE_SIZE[0], MARIO_IDLE_SIZE[1]);
}

void MarioTheme::end(MatrixPanel_I2S_DMA *panel) {
  panel->setFont(nullptr);   // back to the normal 6x8 font for the other features
  panel->setTextWrap(true);
}

void MarioTheme::update(MatrixPanel_I2S_DMA *panel, const struct tm &now) {
  if (now.tm_min != lastMinute) {
    bool first = lastMinute < 0;
    lastMinute = now.tm_min;
    snprintf(hourText, sizeof(hourText), "%d", now.tm_hour);
    snprintf(minuteText, sizeof(minuteText), "%02d", now.tm_min);
    if (first) drawBlocks(panel);   // just show the time
    else jumpRequested = true;      // the blocks show the new time when Mario hits them
  }

  if (jumpRequested && mario == STANDING) {
    jumpRequested = false;
    mario = GOING_UP;
    lastMarioStep = 0;   // start right away
  }
  if (mario != STANDING && millis() - lastMarioStep >= MARIO_STEP_MS) {
    lastMarioStep = millis();
    stepMario(panel);
  }
  if (bumping && millis() - lastBlockStep >= BLOCK_STEP_MS) {
    lastBlockStep = millis();
    stepBlocks(panel);
  }
}

// Both blocks with their text, at the current blockY
void MarioTheme::drawBlocks(MatrixPanel_I2S_DMA *panel) {
  const int xs[2] = {HOUR_X, MINUTE_X};
  const char *texts[2] = {hourText, minuteText};
  panel->setTextColor(0x0000);
  for (int i = 0; i < 2; i++) {
    panel->drawRGBBitmap(xs[i], blockY, BLOCK, BLOCK_SIZE[0], BLOCK_SIZE[1]);
    panel->setCursor(xs[i] + (strlen(texts[i]) == 1 ? 6 : 2), blockY + 12);
    panel->print(texts[i]);
  }
}

// One step of the jump: erase Mario, move him 3 px, draw him again
void MarioTheme::stepMario(MatrixPanel_I2S_DMA *panel) {
  panel->fillRect(MARIO_X, marioY, MARIO_JUMP_SIZE[0], MARIO_JUMP_SIZE[1], SKY_COLOR);

  if (mario == GOING_UP) {
    marioY -= MARIO_STEP;
    if (marioY < blockY + BLOCK_SIZE[1]) {   // his head reached the blocks: bump them
      bumping = true;
      blockDir = -1;
      lastBlockStep = 0;
      mario = GOING_DOWN;
    } else if (MARIO_START_Y - marioY >= JUMP_HEIGHT) {
      mario = GOING_DOWN;
    }
  } else {
    marioY += MARIO_STEP;
    if (marioY >= MARIO_START_Y) {   // landed
      marioY = MARIO_START_Y;
      mario = STANDING;
      panel->drawRGBBitmap(MARIO_X, marioY, MARIO_IDLE, MARIO_IDLE_SIZE[0], MARIO_IDLE_SIZE[1]);
      return;
    }
  }
  panel->drawRGBBitmap(MARIO_X, marioY, MARIO_JUMP, MARIO_JUMP_SIZE[0], MARIO_JUMP_SIZE[1]);
}

// One step of the bump: the blocks go up 4 px and back down
void MarioTheme::stepBlocks(MatrixPanel_I2S_DMA *panel) {
  panel->fillRect(HOUR_X, blockY, MINUTE_X + BLOCK_SIZE[0] - HOUR_X, BLOCK_SIZE[1], SKY_COLOR);
  blockY += BLOCK_STEP * blockDir;
  if (BLOCK_START_Y - blockY >= BUMP_HEIGHT) blockDir = 1;
  if (blockY >= BLOCK_START_Y) {
    blockY = BLOCK_START_Y;
    bumping = false;
  }
  drawBlocks(panel);
}
