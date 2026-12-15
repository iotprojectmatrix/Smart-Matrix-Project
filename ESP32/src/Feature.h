// The contract every feature (mode) of the display follows: clock, image, GIF, text...
// ESP32.ino runs one feature at a time:
//   begin()  when the feature is chosen. Draw on the panel you get; never create your own.
//   update() called over and over from loop(). Do one small step and return quickly: no delay().
//   end()    before switching to another feature. Free big buffers here.
//   redraw() draw the whole panel again, because something was drawn over it. By default: end() and begin().
//   alerting() true while an alert (TIME UP, a reminder) is on: loop() keeps it on the panel until it's over.
#pragma once
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

class Feature {
public:
  virtual const char *name() = 0;   // short name, for messages
  virtual void begin(MatrixPanel_I2S_DMA *panel) = 0;
  virtual void update() = 0;
  virtual void end() {}
  virtual void redraw(MatrixPanel_I2S_DMA *panel) { end(); begin(panel); }
  virtual bool alerting() { return false; }
  virtual ~Feature() {}

protected:
  // Writes a short text (up to 10 characters) in the middle of the panel
  void showText(MatrixPanel_I2S_DMA *panel, const char *text) {
    panel->setFont(nullptr);
    panel->setTextSize(1);
    int x = (panel->width() - 6 * (int)strlen(text)) / 2;   // characters are 6x8 pixels
    int y = (panel->height() - 8) / 2;
    panel->setTextColor(panel->color565(255, 255, 255));
    panel->setCursor(x, y);
    panel->print(text);
  }

  // Placeholder for features that aren't written yet: shows the feature's name
  void showName(MatrixPanel_I2S_DMA *panel) {
    char text[11];
    int i = 0;
    for (const char *c = name(); *c && i < 10; c++) text[i++] = toupper(*c);
    text[i] = '\0';
    showText(panel, text);
  }
};
