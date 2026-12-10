#pragma once
#include <stdint.h>

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

const int NIGHT_FROM_HOUR = 20;
const int NIGHT_TO_HOUR = 6;
const int FADE_STEPS = 16;
const int FADE_STEP_MS = 62;
const int FRAME_MS = 40;
const int TWINKLE_STEP_MS = 110;


const uint16_t DAY_TOP = rgb(28, 44, 110);
const uint16_t DAY_BOTTOM = rgb(25, 80, 160);
const uint16_t DAY_GLOW = rgb(110, 195, 255);
const uint16_t NIGHT_TOP = rgb(28, 26, 38);
const uint16_t NIGHT_BOTTOM = rgb(30, 22, 58);
const uint16_t NIGHT_GLOW = rgb(115, 36, 150);
const uint16_t SUN_CORE = rgb(255, 255, 248);
const uint16_t SUN_RING = rgb(255, 255, 150);
const uint16_t SUN_HALO = rgb(230, 243, 227);
const uint16_t RING_COLOR = rgb(222, 212, 192);
const uint16_t STAR_COLOR = rgb(235, 238, 255);
const uint16_t DATE_DAY = rgb(252, 248, 170);
const uint16_t DATE_NIGHT = rgb(178, 158, 255);
const uint16_t DIGIT = rgb(235, 250, 255);
const uint16_t DIGIT_EDGE = rgb(55, 130, 215);
const uint16_t SPARK = rgb(255, 250, 160);
const uint16_t WHITE = rgb(255, 255, 255);

const uint16_t BANDS[17] = {
    rgb(240, 170, 115), rgb(240, 170, 115), rgb(240, 170, 115),
    rgb(255, 185, 120), rgb(255, 185, 120),
    rgb(250, 150, 95), rgb(250, 150, 95), rgb(250, 150, 95),
    rgb(250, 212, 140), rgb(250, 212, 140), rgb(250, 212, 140),
    rgb(250, 150, 95),
    rgb(225, 130, 95), rgb(225, 130, 95), rgb(225, 130, 95),
    rgb(225, 130, 95), rgb(225, 130, 95),
};

const float SUN_X = 6, SUN_Y = 59;
const float SUN_GLOW_R = 42;
const float SUN_CORE_R = 4.2f, SUN_RING_R = 6.0f, SUN_HALO_R = 7.5f;
const int SUN_GLOW_PCT = 90;
const int SUN_HALO_PCT = 60;
const float NIGHT_GLOW_X = 14, NIGHT_GLOW_Y = 46;
const float NIGHT_GLOW_RX = 28, NIGHT_GLOW_RY = 13;
const int PLANET_X = 50, PLANET_Y = 52;
const float PLANET_R = 8.6f;
const float RING_RX = 16, RING_RY = 4.5f;
const int DATE_Y = 3;
const int TIME_Y = 17;
const int DIGIT_X[4] = {4, 16, 40, 52};
const int COLON_X = 32;
const int COLON_Y[2] = {21, 25};

const int TURN_MS = 12000;
const int LIGHT_UP_MS = 300;
const int SPARKS_PER_DIGIT = 10;
const int SPARK_LIFE_MS = 700;
const int COMET_MS = 800;
const float COMET_VX = -0.08f;
const float COMET_VY = 0.025f;
const int COMET_TAIL = 12;

const uint8_t STARS[][3] = {
    {41, 12, 0}, {50, 36, 0}, {9, 12, 0}, {46, 41, 0}, {27, 46, 0}, {11, 55, 0}, {53, 13, 0},
    {30, 34, 0}, {60, 62, 0}, {15, 39, 0}, {3, 48, 0}, {22, 58, 0}, {5, 14, 0}, {37, 60, 0},
    {18, 13, 1}, {39, 38, 1}, {13, 35, 1}, {47, 11, 1}, {8, 42, 1}, {26, 63, 1}, {56, 35, 1},
    {2, 60, 1}, {33, 49, 1}, {62, 12, 1},
    {31, 11, 2}, {44, 35, 2}, {24, 54, 2}, {58, 40, 2}, {6, 59, 2}, {20, 38, 2}, {50, 14, 2},
};
const int STAR_COUNT = sizeof(STARS) / sizeof(STARS[0]);
const int LAYER_MS[3] = {330, 200, 100};
const int LAYER_NIGHT[3] = {45, 70, 100};
const int LAYER_DAY[3] = {15, 22, 30};


static const char *const DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char *const MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                     "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
