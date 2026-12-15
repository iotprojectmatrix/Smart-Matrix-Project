// Shows text sent from the web page, laid out the way it reads best:
//   it fits: as big as possible, word-wrapped, centred, standing still
//   it doesn't fit (or scrolling is chosen): one line moving smoothly from right to left, round and round
// The look (sizes, colors, speeds) is in TextAssets.h.
#pragma once
#include "../../Feature.h"
#include "TextAssets.h"

class TextFeature : public Feature {
public:
  TextFeature() { setText(TEXT_DEFAULT); }
  const char *name() override { return "text"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override;

  void setText(const char *utf8);   // as typed on the web page. A new line in it starts a new line
  void setColor(int index);         // one of TEXT_COLORS
  void setSpeed(int index);         // one of TEXT_SPEEDS
  void setScroll(bool always);      // true: scroll even when the text fits
  void setTop(int row) { areaTop = row; }   // lay out and draw only from this row down

private:
  static const int MAX_LINES = 16;
  struct Line { int start, length; };   // part of text[]

  void layout();
  bool fitStill();
  bool wrap(TextSize tryThis, int maxWidth);
  int inkWidth(uint8_t code, int &firstColumn);
  int widthOf(int start, int count, TextSize tryThis);
  bool rowHasText(int y);
  void paint(int offset);
  void place(int start, int count, int x);
  void drawBand(int bandTop);
  uint16_t colorAt(int x, int y);
  int scrollOffset(uint32_t now);

  MatrixPanel_I2S_DMA *panel = nullptr;
  uint8_t text[TEXT_MAX_CHARS + 1];   // the font's codes: one byte per character, '\n' between lines
  int length = 0;
  int color = TEXT_DEFAULT_COLOR;
  int speed = TEXT_DEFAULT_SPEED;
  bool alwaysScroll = false;
  int areaTop = 0;

  // Worked out by layout()
  bool scrolling = false;
  TextSize size = {1, 1};
  Line lines[MAX_LINES];
  int lineCount = 0;
  int top = 0;         // row of the first line
  int step = 0;        // rows from one line to the next
  int period = 0;      // scrolling: pixels from one start of the text to the next

  bool dirty = true;              // lay out again on the next update()
  uint8_t *columns = nullptr;     // one byte of font pixels per panel column, for the band being drawn
  int shownOffset = -1;           // scroll position on the panel now, -1 = paint again
  uint32_t scrollStart = 0;       // millis() when the text started scrolling
  uint32_t paintedAt = 0;         // millis() of the last paint
};
