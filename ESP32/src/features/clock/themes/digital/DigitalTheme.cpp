#include <Arduino.h>
#include "DigitalTheme.h"

static const char *DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char *MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                               "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

// Rows on the 64x64 panel. The built-in font is 6x8 px per character at size 1, 12x16 at size 2.
static const int DATE_Y = 4;    // size 1: rows 4-11
static const int TIME_Y = 20;   // size 2: rows 20-35
// The seconds dial: a ring of exactly 60 pixels, rows 45-62, one more lit each second, the seconds inside
static const float DIAL_X = 31.5f, DIAL_Y = 53.5f, DIAL_R = 9;
static const int DIAL_TEXT_Y = 50;
// Low power: the time alone, in the middle
static const int LOW_POWER_TIME_Y = 24;

void DigitalTheme::begin(MatrixPanel_I2S_DMA *panel) {
    panel->setFont(nullptr);
    panel->setTextWrap(false);
    lastSecond = -1;
    lastDate[0] = lastTime[0] = '\0';
    if (dialCount == 0) makeDial();
}

// The pixels on the circle, clockwise from the top
void DigitalTheme::makeDial() {
    float angles[sizeof(dialX)];
    for (int y = DIAL_Y - DIAL_R - 1; y <= DIAL_Y + DIAL_R + 1; y++)
        for (int x = DIAL_X - DIAL_R - 1; x <= DIAL_X + DIAL_R + 1; x++) {
            if (fabsf(hypotf(x - DIAL_X, y - DIAL_Y) - DIAL_R) >= 0.5f) continue;
            float a = atan2f(x - DIAL_X, DIAL_Y - y);
            if (a < 0) a += 6.2832f;
            int i = dialCount++;
            for (; i > 0 && angles[i - 1] > a; i--) {
                angles[i] = angles[i - 1];
                dialX[i] = dialX[i - 1];
                dialY[i] = dialY[i - 1];
            }
            angles[i] = a;
            dialX[i] = x;
            dialY[i] = y;
        }
}

void DigitalTheme::end(MatrixPanel_I2S_DMA *panel) {
    panel->setTextSize(1);
    panel->setTextWrap(true);
}

void DigitalTheme::update(MatrixPanel_I2S_DMA *panel, const struct tm &now) {
    if (now.tm_sec == lastSecond) return;   // redraw once a second
    bool firstDraw = lastSecond < 0;
    lastSecond = now.tm_sec;

    if (lowPower) {   // only the time: the date and the seconds dial would light more pixels
        char time[sizeof(lastTime)];
        snprintf(time, sizeof(time), "%02d:%02d", now.tm_hour % 100, now.tm_min % 100);
        if (firstDraw || strcmp(time, lastTime) != 0) {
            printCentered(panel, time, LOW_POWER_TIME_Y, 2, color);
            strcpy(lastTime, time);
        }
        return;
    }

    char date[sizeof(lastDate)];
    snprintf(date, sizeof(date), "%s %d %s", DAYS[now.tm_wday % 7], now.tm_mday, MONTHS[now.tm_mon % 12]);
    if (firstDraw || strcmp(date, lastDate) != 0) {
    printCentered(panel, date, DATE_Y, 1, dimmed(color, 60));
    strcpy(lastDate, date);
    }


    char time[sizeof(lastTime)];
    snprintf(time, sizeof(time), "%02d:%02d", now.tm_hour % 100, now.tm_min % 100);
    if (firstDraw || strcmp(time, lastTime) != 0) {
    printCentered(panel, time, TIME_Y, 2, color);
    strcpy(lastTime, time);
    }

    drawSecondsDial(panel, now.tm_sec);
}

// Clears and writes the text in the middle of panel
void DigitalTheme::printCentered(MatrixPanel_I2S_DMA *panel, const char *text, int y, uint8_t size,
                                 uint16_t textColor) {
    int width = (int)strlen(text) * 6 * size - size;   // 6 px per character, minus the last gap
    panel->fillRect(0, y, panel->width(), 8 * size, 0);
    panel->setTextSize(size);
    panel->setTextColor(textColor);
    panel->setCursor((panel->width() - width) / 2, y);
    panel->print(text);
}

void DigitalTheme::drawSecondsDial(MatrixPanel_I2S_DMA *panel, int second) {
    // tm_sec can be 60 on a leap second which but last one was in 2016 sooooo don't think its gonna happen
    // but i wish it happens so we use the min ^_^
    int lit = min((second + 1) * dialCount / 60, dialCount);
    uint16_t dark = dimmed(color, 20);
    for (int i = 0; i < dialCount; i++) panel->drawPixel(dialX[i], dialY[i], i < lit ? color : dark);
    char text[4];
    snprintf(text, sizeof(text), "%02d", second);
    panel->setTextSize(1);
    panel->setTextColor(dimmed(color, 60), 0);   // with a background: covers the last seconds
    panel->setCursor((panel->width() - 11) / 2, DIAL_TEXT_Y);
    panel->print(text);
}


uint16_t DigitalTheme::dimmed(uint16_t rgb565, uint8_t percent) {
    uint16_t r = ((rgb565 >> 11) & 0x1F) * percent / 100;
    uint16_t g = ((rgb565 >> 5) & 0x3F) * percent / 100;
    uint16_t b = (rgb565 & 0x1F) * percent / 100;
    return (r << 11) | (g << 5) | b;
}
