#include <Arduino.h>
#include "SpaceTheme.h"

static const int W = 64, H = 64;


// mixes two RGB565 colors landing part/whole of the way from a to b with rounding.
// res = (1-t)*a + t*b where t = p/w
static uint16_t blend(uint16_t a, uint16_t b, int part, int whole) {
    int rest = whole - part;
    int red = (((a >> 11) & 0x1F) * rest + ((b >> 11) & 0x1F) * part + whole / 2) / whole;
    int green = (((a >> 5) & 0x3F) * rest + ((b >> 5) & 0x3F) * part + whole / 2) / whole;
    int blue = ((a & 0x1F) * rest + (b & 0x1F) * part + whole / 2) / whole;
    return (red << 11) | (green << 5) | blue;
}

static uint16_t dim(uint16_t c, float brightness) {
    return blend(0x0000, c, brightness * 100, 100);
}

static float distance(float x1, float y1, float x2, float y2) {
    return sqrtf((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2));
}

uint16_t SpaceTheme::dayToNight(uint16_t day, uint16_t night) {
    return blend(day, night, nightLevel, FADE_STEPS);
}

// move pixel x,y percent% to color
void SpaceTheme::addLight(int x, int y, uint16_t color, int percent) {
    if (x < 0 || x >= W || y < 0 || y >= H || percent <= 0) return;
    frame->drawPixel(x, y, blend(frame->getPixel(x, y), color, min(percent, 100), 100));
}


void SpaceTheme::begin(MatrixPanel_I2S_DMA *panel) {
    if (!frame) frame = new GFXcanvas16(W, H);
    if (!background) background = new uint16_t[W * H];
    frame->setFont(nullptr);
    frame->setTextWrap(false);
    nightLevel = -1;
    lastFrame = 0;
    digits[0] = '\0';
    for (Spark &s : sparks) s.alive = false;
    for (Comet &c : comets) c.alive = false;
    nextComet = millis() + COMET_GAP_MIN_MS;
}

void SpaceTheme::end(MatrixPanel_I2S_DMA *panel) {
    delete frame;
    frame = nullptr;
    delete[] background;
    background = nullptr;
    panel->setFont(nullptr);
    panel->setTextSize(1);
    panel->setTextWrap(true);
}

void SpaceTheme::update(MatrixPanel_I2S_DMA *panel, const struct tm &now) {
    uint32_t ms = millis();
    if (lastFrame != 0 && ms - lastFrame < FRAME_MS) return;
    lastFrame = ms;

    // first time go there, after that fade
    bool isNight = nightPreview || now.tm_hour >= NIGHT_FROM_HOUR || now.tm_hour < NIGHT_TO_HOUR;
    int target = isNight ? FADE_STEPS : 0;
    if (nightLevel < 0) {
        nightLevel = target;
        makeBackground();
    } 
    else if (nightLevel != target && ms - lastFadeStep >= FADE_STEP_MS) {
        lastFadeStep = ms;
        nightLevel += (target > nightLevel) ? 1 : -1;
        makeBackground();
    }

    // put the frame together back to front then copy it to the panel:
    // every pixel once with its final colour
    memcpy(frame->getBuffer(), background, W * H * 2);
    drawStars(ms);
    drawComets(ms);
    drawPlanet(ms);
    drawDate(now);
    drawTime(now, ms);
    drawSparks(ms);
    panel->drawRGBBitmap(0, 0, frame->getBuffer(), W, H);
}


// ---- Background

void SpaceTheme::makeBackground() {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            background[y * W + x] = dayToNight(dayColor(x, y), nightColor(x, y));
}

uint16_t SpaceTheme::dayColor(int x, int y) {
    // gradient from top to bottom
    uint16_t c = blend(DAY_TOP, DAY_BOTTOM, y, H - 1);

    // color around the sun
    float d = distance(x, y, SUN_X, SUN_Y) / SUN_GLOW_R;
    float glow = 1 - d * d;
    if (glow > 0) c = blend(c, DAY_GLOW, glow * SUN_GLOW_PCT, 100);

    // The sun
    d *= SUN_GLOW_R;
    if (d < SUN_CORE_R) return SUN_CORE;
    if (d < SUN_RING_R) return SUN_RING;
    if (d < SUN_HALO_R) return blend(c, SUN_HALO, SUN_HALO_PCT, 100);
    return c;
}

uint16_t SpaceTheme::nightColor(int x, int y) {
    uint16_t c = blend(NIGHT_TOP, NIGHT_BOTTOM, y, H - 1);

    // A purple glow shaped like an ellipse
    float ex = (x - NIGHT_GLOW_X) / NIGHT_GLOW_RX;
    float ey = (y - NIGHT_GLOW_Y) / NIGHT_GLOW_RY;
    float glow = 1 - (ex * ex + ey * ey);
    if (glow > 0) c = blend(c, NIGHT_GLOW, glow * glow * 100, 100);
    return c;
}


void SpaceTheme::drawStars(uint32_t ms) {
    for (int i = 0; i < STAR_COUNT; i++) {
        int layer = STARS[i][2];
        int shift = (ms / LAYER_MS[layer]) % W; // how far it moved to the left
        int x = (STARS[i][0] + W - shift) % W; // new x pos
        // twinkle brighter for 8 steps, dimmer for 8, each star starting at its own step
        int phase = (ms / TWINKLE_STEP_MS + i * 5) % 16;
        int twinkle = 8 + (phase < 8 ? phase : 15 - phase);   // 8 up to 15 and back
        // faint by day bright at night
        int bright = (LAYER_DAY[layer] * (FADE_STEPS - nightLevel) + LAYER_NIGHT[layer] * nightLevel) / FADE_STEPS;
        addLight(x, STARS[i][1], STAR_COLOR, bright * twinkle / 15);
    }
}

// At night a comet every COMET_GAP_MIN_MS to COMET_GAP_MAX_MS, up to COMET_COUNT at once
void SpaceTheme::drawComets(uint32_t ms) {
    if (cometRequested || (nightLevel == FADE_STEPS && (int32_t)(ms - nextComet) >= 0)) {
        cometRequested = false;
        nextComet = ms + random(COMET_GAP_MIN_MS, COMET_GAP_MAX_MS);
        launchComet(ms);
    }
    for (Comet &c : comets) {
        if (!c.alive) continue;
        uint32_t age = ms - c.born;
        if (age >= c.life) {
            c.alive = false;
            continue;
        }
        uint32_t in = c.life * COMET_FADE_IN_PCT / 100;
        int fade = age < in ? 100 * age / in : 100 * (c.life - age) / (c.life - in);
        float headX = c.x + age * c.vx;
        float headY = c.y + age * c.vy;
        float length = sqrtf(c.vx * c.vx + c.vy * c.vy);
        for (int t = 0; t < c.tail; t++)
            addLight(roundf(headX - t * c.vx / length), roundf(headY - t * c.vy / length), WHITE,
                     fade * (c.tail - t) / c.tail);
    }
}

// Anywhere in the upper part of the sky, going down to the left or to the right
void SpaceTheme::launchComet(uint32_t ms) {
    for (Comet &c : comets) {
        if (c.alive) continue;
        float angle = random(COMET_ANGLE_MIN, COMET_ANGLE_MAX + 1) * 0.01745f;
        float speed = random(COMET_SPEED_MIN, COMET_SPEED_MAX + 1) / 1000.0f;
        float x = random(24, 72);
        bool right = random(2);
        c = {right ? W - 1 - x : x, (float)random(-4, 40), (right ? 1 : -1) * cosf(angle) * speed, sinf(angle) * speed,
             ms, (uint16_t)random(COMET_LIFE_MIN_MS, COMET_LIFE_MAX_MS + 1), (uint8_t)random(COMET_TAIL_MIN, COMET_TAIL_MAX + 1), true};
        return;
    }
}


void SpaceTheme::drawPlanet(uint32_t ms) {
    drawRing(false);   // the back of the ring, behind the ball

    float turned = (ms % TURN_MS) * 6.283f / TURN_MS;   // 0 to 2 pi
    for (int row = -8; row <= 8; row++)
        for (int col = -9; col <= 9; col++) {
            // (nx, ny): where on the ball, -1 to 1. nz: how much that spot faces us.
            float nx = col / PLANET_R, ny = row / PLANET_R;
            if (nx * nx + ny * ny > 1) continue;   // not on the ball
            float nz = sqrtf(1 - nx * nx - ny * ny);

            uint16_t c = BANDS[row + 8];
            float around = asinf(nx / sqrtf(1 - ny * ny)) + turned;   // how far around the ball
            if (sinf(3 * around + row) > 0.75f) c = dim(c, 0.78f);   // a darker patch

            // The side facing the light is bright, the other side dark
            float dayLight = 0.32f + 0.8f * max(0.0f, -0.75f * nx + 0.35f * ny + 0.56f * nz);
            float nightLight = 0.28f + 0.8f * max(0.0f, -0.45f * nx - 0.6f * ny + 0.66f * nz);
            float light = (dayLight * (FADE_STEPS - nightLevel) + nightLight * nightLevel) / FADE_STEPS;
            frame->drawPixel(PLANET_X + col, PLANET_Y + row, dim(c, min(light, 1.0f)));
        }

    drawRing(true);    // the front of the ring, over the ball
}

// The ring is a thin oval. Its top half is behind the planet, its bottom half in front.
void SpaceTheme::drawRing(bool front) {
    for (int i = 0; i < 160; i++) {
        float a = i * 6.283f / 160;
        if ((sinf(a) >= 0) != front) continue;
        int x = roundf(PLANET_X + RING_RX * cosf(a));
        int y = roundf(PLANET_Y + 0.5f + RING_RY * sinf(a));
        addLight(x, y, front ? RING_COLOR : dim(RING_COLOR, 0.85f), 100);
    }
}



void SpaceTheme::drawDate(const struct tm &now) {
    char date[16];
    snprintf(date, sizeof(date), "%s %d %s", DAYS[now.tm_wday % 7], now.tm_mday, MONTHS[now.tm_mon % 12]);
    int width = strlen(date) * 6 - 1;
    frame->setTextSize(1);
    frame->setTextColor(dayToNight(DATE_DAY, DATE_NIGHT));
    frame->setCursor((W - width) / 2, DATE_Y);
    frame->print(date);
}

void SpaceTheme::drawTime(const struct tm &now, uint32_t ms) {
    char next[8];
    snprintf(next, sizeof(next), "%02d%02d", now.tm_hour, now.tm_min);

    // A digit that changed (not the first time) lights up and throws sparks
    for (int i = 0; i < 4; i++)
        if (digits[0] != '\0' && next[i] != digits[i]) {
            changedAt[i] = ms;
            for (int n = 0; n < SPARKS_PER_DIGIT; n++) {
                for (Spark &s : sparks) {
                    if (s.alive) continue;   // find a free one
                    float angle = random(0, 628) / 100.0f;   // any direction
                    float speed = random(40, 110) / 100.0f;  // 0.4 to 1.1 px per frame
                    s = {DIGIT_X[i] + random(0, 10) * 1.0f, TIME_Y + random(0, 14) * 1.0f,
                         cosf(angle) * speed, sinf(angle) * speed - 0.3f, ms, true};
                    break;
                }
            }
        }
    strcpy(digits, next);

    // The outline: the digits in blue, moved 1 px in each of the 8 directions
    frame->setTextSize(2);
    frame->setTextColor(DIGIT_EDGE);
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            for (int i = 0; i < 4; i++) {
                frame->setCursor(DIGIT_X[i] + dx, TIME_Y + dy);
                frame->print(digits[i]);
            }
    // Then the digits themselves. Just after a change, a digit goes from blue to white.
    for (int i = 0; i < 4; i++) {
        uint32_t age = ms - changedAt[i];
        uint16_t c = age < LIGHT_UP_MS ? blend(DIGIT_EDGE, DIGIT, age, LIGHT_UP_MS) : DIGIT;
        frame->setTextColor(c);
        frame->setCursor(DIGIT_X[i], TIME_Y);
        frame->print(digits[i]);
    }
    // The colon: two white dots with a blue edge
    for (int y : COLON_Y) {
        frame->fillRect(COLON_X - 1, y - 1, 4, 4, DIGIT_EDGE);
        frame->fillRect(COLON_X, y, 2, 2, DIGIT);
    }
}

void SpaceTheme::drawSparks(uint32_t ms) {
    for (Spark &s : sparks) {
        if (!s.alive) continue;
        uint32_t age = ms - s.born;
        if (age > SPARK_LIFE_MS) {
            s.alive = false;
            continue;
        }
        s.x += s.vx;
        s.y += s.vy;
        s.vy += 0.04f;   // they fall a little
        // White at first, then pale yellow, fading out. Every other frame dimmer: they glitter.
        int left = 100 - 100 * age / SPARK_LIFE_MS;
        int glitter = (ms / FRAME_MS) % 2 ? 100 : 60;
        addLight(roundf(s.x), roundf(s.y), blend(SPARK, WHITE, left, 100), min(100, left + 30) * glitter / 100);
    }
}
