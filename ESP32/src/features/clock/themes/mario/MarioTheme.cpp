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

// Night constants
static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
static const int NIGHT_FROM_HOUR = 20;
static const int NIGHT_TO_HOUR = 6;
static const uint16_t NIGHT_SKY = rgb(14, 18, 52);
static const uint16_t MOON_COLOR = rgb(255, 236, 160);
static const int MOON_X = 1, MOON_Y = 2;
static const char *const MOON[] = {
    "...##..",
    ".###...",
    ".##....",
    "###....",
    "####...",
    ".####..",
    ".######",
    "...##..",
};

static const uint8_t STARS_POS[][2] = {
    {16, 1}, {29, 2}, {45, 1}, {58, 2}, {3, 15}, {11, 18}, {17, 29}, {45, 31}, {57, 27},
};
static const uint8_t STAR_COUNT = sizeof(STARS_POS) / sizeof(STARS_POS[0]);

static const int TWINKLE_STEP_MS = 120;
static const int FADE_STEPS = 16;
static const int FADE_STEP_MS = 125;



void MarioTheme::begin(MatrixPanel_I2S_DMA *panel) {
    // Start from scratch every time: begin() runs again after every feature switch
    mario = STANDING;
    marioY = MARIO_START_Y;
    jumpRequested = false;
    bumping = false;
    blockY = BLOCK_START_Y;
    hourText[0] = minuteText[0] = nextHour[0] = nextMinute[0] = '\0';
    lastMinute = -1;
    lastMarioStep = lastBlockStep = 0;
    nightLevel = -1;

    panel->setFont(&Super_Mario_Bros__24pt7b);
    panel->setTextSize(1);
    panel->setTextWrap(false);
}

void MarioTheme::end(MatrixPanel_I2S_DMA *panel) {
    panel->setFont(nullptr);   // back to the normal 6x8 font for the other features
    panel->setTextWrap(true);
}

void MarioTheme::update(MatrixPanel_I2S_DMA *panel, const struct tm &now) {
    // Day or night? The first time, draw it straight away. After that, fade one step at a time.
    bool isNight = nightPreview || now.tm_hour >= NIGHT_FROM_HOUR || now.tm_hour < NIGHT_TO_HOUR;
    int target = isNight ? FADE_STEPS : 0;
    if (nightLevel < 0) {
        nightLevel = target;
        drawScene(panel);
    } else if (nightLevel != target && millis() - lastFadeStep >= FADE_STEP_MS) {
        lastFadeStep = millis();
        nightLevel += (target > nightLevel) ? 1 : -1;
        drawScene(panel);
    }
    if (nightLevel > 0) twinkle(panel);

    if (now.tm_hour * 60 + now.tm_min != lastMinute) {   // the hour too: a new time zone can keep the minute
        bool first = lastMinute < 0;
        lastMinute = now.tm_hour * 60 + now.tm_min;
        snprintf(nextHour, sizeof(nextHour), "%d", now.tm_hour);
        snprintf(nextMinute, sizeof(nextMinute), "%02d", now.tm_min);
        if (first) {   // just show the time
            strcpy(hourText, nextHour);
            strcpy(minuteText, nextMinute);
            drawBlocks(panel);
        } else {
            jumpRequested = true;   // the blocks show the new time when Mario hits them
        }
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

// The whole picture. Mario and the blocks are drawn where they are now, so this also works mid-jump.
void MarioTheme::drawScene(MatrixPanel_I2S_DMA *panel) {
    // Paint the sky only where nothing else will be drawn, so each pixel gets its colour once.
    // (fillScreen first, then the sprites, made every fade step flash plain sky: that was the flicker.)
    for (int y = 0; y < panel->height(); y++)
        for (int x = 0; x < panel->width(); x++)
            if (!coveredAt(x, y)) panel->drawPixel(x, y, skyColor());
    if (nightLevel > 0) {
        drawMoon(panel);
        drawStars(panel);
    }
    for (int x = 0; x < panel->width(); x += 8) drawSprite(panel, x, GROUND_Y, GROUND, 8, 8);
    drawSprite(panel, 43, 47, BUSH, 21, 9);
    drawSprite(panel, 0, 34, HILL, 20, 22);
    drawSprite(panel, 0, 21, CLOUD1, 13, 12);
    drawSprite(panel, 51, 7, CLOUD2, 13, 12);

    drawBlocks(panel);
    if (mario == STANDING) drawSprite(panel, MARIO_X, marioY, MARIO_IDLE, MARIO_IDLE_SIZE[0], MARIO_IDLE_SIZE[1]);
    else drawSprite(panel, MARIO_X, marioY, MARIO_JUMP, MARIO_JUMP_SIZE[0], MARIO_JUMP_SIZE[1]);
}

// True if (x, y) is drawn by something other than the sky: a sprite's box, the moon or a star
bool MarioTheme::coveredAt(int x, int y) const {
    // Is (x, y) inside the box that starts at (bx, by) and is w by h pixels?
    auto inBox = [x, y](int bx, int by, int w, int h) {
        return x >= bx && x < bx + w && y >= by && y < by + h;
    };
    if (y >= GROUND_Y) return true;
    if (inBox(43, 47, 21, 9) || inBox(0, 34, 20, 22)) return true;    // bush, hill
    if (inBox(0, 21, 13, 12) || inBox(51, 7, 13, 12)) return true;    // clouds
    if (inBox(HOUR_X, blockY, MINUTE_X + BLOCK_SIZE[0] - HOUR_X, BLOCK_SIZE[1])) return true;   // both blocks
    if (mario == STANDING ? inBox(MARIO_X, marioY, MARIO_IDLE_SIZE[0], MARIO_IDLE_SIZE[1])
                          : inBox(MARIO_X, marioY, MARIO_JUMP_SIZE[0], MARIO_JUMP_SIZE[1])) return true;
    if (nightLevel > 0) {
        int row = y - MOON_Y, col = x - MOON_X;
        if (row >= 0 && row < (int)(sizeof(MOON) / sizeof(MOON[0])) && col >= 0 &&
            col < (int)strlen(MOON[row]) && MOON[row][col] == '#') return true;
        for (uint8_t i = 0; i < STAR_COUNT; i++)
            if (x == STARS_POS[i][0] && y == STARS_POS[i][1]) return true;
    }
    return false;
}

// Both blocks with their text, at the current blockY
void MarioTheme::drawBlocks(MatrixPanel_I2S_DMA *panel) {
    const int xs[2] = {HOUR_X, MINUTE_X};
    const char *texts[2] = {hourText, minuteText};
    for (int i = 0; i < 2; i++) {
        // Print the digits into a small 1-bit canvas (off screen) first. Then each block pixel is
        // drawn once, black where a digit is. Drawing the block and then printing over it made the
        // digits flash the block colour at every fade step.
        GFXcanvas1 digits(BLOCK_SIZE[0], BLOCK_SIZE[1]);
        digits.setFont(&Super_Mario_Bros__24pt7b);
        digits.setTextWrap(false);
        digits.setCursor(strlen(texts[i]) == 1 ? 6 : 2, 12);
        digits.print(texts[i]);

        for (int row = 0; row < BLOCK_SIZE[1]; row++)
            for (int col = 0; col < BLOCK_SIZE[0]; col++) {
                uint16_t color = digits.getPixel(col, row) ? 0x0000 : filter(BLOCK[row * BLOCK_SIZE[0] + col]);
                panel->drawPixel(xs[i] + col, blockY + row, color);
            }
    }
}

// One step of the jump: erase Mario, move him 3 px, draw him again
void MarioTheme::stepMario(MatrixPanel_I2S_DMA *panel) {
    panel->fillRect(MARIO_X, marioY, MARIO_JUMP_SIZE[0], MARIO_JUMP_SIZE[1], skyColor());

    if (mario == GOING_UP) {
        marioY -= MARIO_STEP;
        if (marioY < blockY + BLOCK_SIZE[1]) {   // his head reached the blocks: bump them
            strcpy(hourText, nextHour);
            strcpy(minuteText, nextMinute);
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
            drawSprite(panel, MARIO_X, marioY, MARIO_IDLE, MARIO_IDLE_SIZE[0], MARIO_IDLE_SIZE[1]);
            return;
        }
    }
    drawSprite(panel, MARIO_X, marioY, MARIO_JUMP, MARIO_JUMP_SIZE[0], MARIO_JUMP_SIZE[1]);
}

// One step of the bump: the blocks go up 4 px and back down
void MarioTheme::stepBlocks(MatrixPanel_I2S_DMA *panel) {
    panel->fillRect(HOUR_X, blockY, MINUTE_X + BLOCK_SIZE[0] - HOUR_X, BLOCK_SIZE[1], skyColor());
    blockY += BLOCK_STEP * blockDir;
    if (BLOCK_START_Y - blockY >= BUMP_HEIGHT) blockDir = 1;
    if (blockY >= BLOCK_START_Y) {
        blockY = BLOCK_START_Y;
        bumping = false;
    }
    drawBlocks(panel);
}

// Night functions

// A colour between the day one and the night one: all day at nightLevel 0, all night at FADE_STEPS
uint16_t MarioTheme::mix(uint16_t day, uint16_t night) const {
    if (nightLevel <= 0) return day;
    if (nightLevel >= FADE_STEPS) return night;
    // RGB565: 5 bits red, 6 bits green, 5 bits blue. Mix each one on its own:
    // day * (steps left) + night * (steps done), rounded to the nearest value with "+ FADE_STEPS / 2".
    // (Without rounding, every step fell a little short and the last step had to catch up: a jump.)
    int dayPart = FADE_STEPS - nightLevel;
    int r = (((day >> 11) & 0x1F) * dayPart + ((night >> 11) & 0x1F) * nightLevel + FADE_STEPS / 2) / FADE_STEPS;
    int g = (((day >> 5) & 0x3F) * dayPart + ((night >> 5) & 0x3F) * nightLevel + FADE_STEPS / 2) / FADE_STEPS;
    int b = ((day & 0x1F) * dayPart + (night & 0x1F) * nightLevel + FADE_STEPS / 2) / FADE_STEPS;
    return (r << 11) | (g << 5) | b;
}

uint16_t MarioTheme::skyColor() const {
    return mix(SKY_COLOR, NIGHT_SKY);
}

// nights is a filter day sky becomes night sky and other colors are dimmed
uint16_t MarioTheme::filter(uint16_t color) const {
    if (nightLevel <= 0) return color;
    if (color == SKY_COLOR) return skyColor();
    uint16_t r = (color >> 11) & 0x1F;
    uint16_t g = (color >> 5) & 0x3F;
    uint16_t b = color & 0x1F;
    uint16_t dimmed = ((r * 55 / 100) << 11) | ((g * 52 / 100) << 5) | (b * 60 / 100);
    return mix(color, dimmed);
}

// drawRGBBitmap, but every pixel goes through filter(). No copy of the sprite is kept.
void MarioTheme::drawSprite(MatrixPanel_I2S_DMA *panel, int x, int y, const uint16_t *bitmap, int w, int h) {
    for (int row = 0; row < h; row++)
        for (int col = 0; col < w; col++)
            panel->drawPixel(x + col, y + row, filter(pgm_read_word(&bitmap[row * w + col])));
}

void MarioTheme::drawMoon(MatrixPanel_I2S_DMA *panel) {
    for (int row = 0; row < (int)(sizeof(MOON) / sizeof(MOON[0])); row++)
        for (int col = 0; MOON[row][col] != '\0'; col++)
            if (MOON[row][col] == '#') panel->drawPixel(MOON_X + col, MOON_Y + row, mix(SKY_COLOR, MOON_COLOR));
}

// A star's colour now: it brightens for 8 steps and dims for 8, each star starting at its own step
uint16_t MarioTheme::starColor(uint8_t i) const {
    uint8_t phase = (tick + i * 7) % 16;                         // 0..15
    uint8_t lvl = 120 + (phase < 8 ? phase : 15 - phase) * 18;   // 120 up to 246, then back
    return rgb(lvl, lvl, lvl * 85 / 100);                        // warm white
}

void MarioTheme::drawStars(MatrixPanel_I2S_DMA *panel) {
    for (uint8_t i = 0; i < STAR_COUNT; i++)
        panel->drawPixel(STARS_POS[i][0], STARS_POS[i][1], mix(SKY_COLOR, starColor(i)));   // fade in with the night
}

void MarioTheme::twinkle(MatrixPanel_I2S_DMA *panel) {
    if (millis() - lastTwinkle < TWINKLE_STEP_MS) return;
    lastTwinkle = millis();
    tick++;
    drawStars(panel);
}
