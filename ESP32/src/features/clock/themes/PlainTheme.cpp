#include <Arduino.h>
#include "PlainTheme.h"

void PlainTheme::update(MatrixPanel_I2S_DMA *panel, const struct tm &now) {
  if (now.tm_sec == lastSecond) return;   // redraw once a second
  lastSecond = now.tm_sec;

  char text[9];
  strftime(text, sizeof(text), "%H:%M:%S", &now);
  int x = (panel->width() - 6 * 8) / 2;   // 8 characters, 6x8 pixels each
  int y = (panel->height() - 8) / 2;
  panel->fillRect(x, y, 6 * 8, 8, 0);     // erase the old time
  panel->setTextColor(panel->color565(255, 255, 255));
  panel->setCursor(x, y);
  panel->print(text);
}
