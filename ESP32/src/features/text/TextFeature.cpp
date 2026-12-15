#include <Arduino.h>
#include "TextFeature.h"
#include "TextCharset.h"
#include <glcdfont.c>   // the built-in 5x7 font from Adafruit GFX: 5 columns per character, bit 0 = top row

// ---------------------------------------------------------------- settings

// Reads one character from UTF-8. Broken bytes give U+FFFD, which shows as '?'.
static const uint8_t *nextUnicode(const uint8_t *s, uint32_t &unicode) {
  uint8_t b = *s++;
  int more = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : b >= 0xC0 ? 1 : 0;
  unicode = b & (0x7F >> more);
  if (b >= 0x80 && b < 0xC0) unicode = 0xFFFD;   // a continuation byte on its own
  for (; more > 0; more--) {
    if ((*s & 0xC0) != 0x80) { unicode = 0xFFFD; break; }   // cut short (never reads past the end)
    unicode = (unicode << 6) | (*s++ & 0x3F);
  }
  return s;
}

// The font's code for a character: '?' if the font doesn't have it, 0 to leave it out
static uint8_t fontCode(uint32_t unicode) {
  if (unicode == '\n') return '\n';
  if (unicode == '\t') return ' ';
  if (unicode < 0x20 || unicode == 0x200D || (unicode >= 0xFE00 && unicode <= 0xFE0F) ||
      (unicode >= 0x1F3FB && unicode <= 0x1F3FF)) return 0;   // control, and the invisible parts of emoji
  for (int code = 1; code < 256; code++)
    if (TEXT_CHARSET[code] == unicode) return code;
  for (const TextAlias &alias : TEXT_ALIASES)
    if (alias.unicode == unicode) return alias.code;
  return '?';
}

// Keeps single spaces between words and no spaces around line breaks, so it lays out cleanly
void TextFeature::setText(const char *utf8) {
  const uint8_t *s = (const uint8_t *)utf8;
  length = 0;
  while (*s && length < TEXT_MAX_CHARS) {
    uint32_t unicode;
    s = nextUnicode(s, unicode);
    uint8_t code = fontCode(unicode);
    int copies = unicode == 0x2026 ? 3 : 1;   // ... typed as one character
    if (copies == 3) code = '.';
    for (; copies > 0 && code && length < TEXT_MAX_CHARS; copies--) {
      bool afterBreak = length == 0 || text[length - 1] == ' ' || text[length - 1] == '\n';
      if (code == ' ' && afterBreak) continue;
      if (code == '\n' && length > 0 && text[length - 1] == ' ') length--;
      if (code == '\n' && length == 0) continue;
      text[length++] = code;
    }
  }
  while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\n')) length--;
  text[length] = '\0';
  dirty = true;
}

void TextFeature::setColor(int index) {
  color = constrain(index, 0, TEXT_COLOR_COUNT - 1);
  shownOffset = -1;   // same layout, new paint
}

void TextFeature::setSpeed(int index) {
  speed = constrain(index, 0, TEXT_SPEED_COUNT - 1);
  dirty = true;   // start the scroll again at the new speed
}

void TextFeature::setScroll(bool always) {
  alwaysScroll = always;
  dirty = true;
}

// ---------------------------------------------------------------- layout

// Width of a character's ink in font columns, and its first inked column. 0 for a space.
int TextFeature::inkWidth(uint8_t code, int &firstColumn) {
  firstColumn = 0;
  if (code == ' ' || code == '\n') return 0;
  const uint8_t *glyph = &font[code * 5];
  int last = 4;
  while (firstColumn < 5 && !glyph[firstColumn]) firstColumn++;
  while (last > firstColumn && !glyph[last]) last--;
  return firstColumn < 5 ? last - firstColumn + 1 : 0;
}

// Pixels from the first ink to the last: letter gaps between the characters, none after the last
int TextFeature::widthOf(int start, int count, TextSize tryThis) {
  int columns = 0, first;
  for (int i = start; i < start + count; i++) {
    bool space = text[i] == ' ' || text[i] == '\n';
    columns += (space ? TEXT_SPACE : inkWidth(text[i], first)) + TEXT_LETTER_GAP;
  }
  if (count > 0) columns -= TEXT_LETTER_GAP;
  return columns * tryThis.x;
}

// Breaks the text into lines no wider than maxWidth, between words. False if a word or the lines don't fit.
bool TextFeature::wrap(TextSize tryThis, int maxWidth) {
  lineCount = 0;
  int i = 0;
  while (i < length) {
    if (lineCount == MAX_LINES) return false;
    int end = i;   // the line so far: text[i, end)
    while (end < length && text[end] != '\n') {
      int wordEnd = end == i ? end : end + 1;   // past the space
      while (wordEnd < length && text[wordEnd] != ' ' && text[wordEnd] != '\n') wordEnd++;
      if (widthOf(i, wordEnd - i, tryThis) > maxWidth) {
        if (end == i) return false;   // a single word wider than the panel
        break;
      }
      end = wordEnd;
    }
    lines[lineCount++] = {i, end - i};
    i = end + 1;   // past the space or line break
  }

  // Each line is 8 font rows tall (the last for g, j, p, q, y). At least 1 empty pixel between lines.
  int rows = 8 * tryThis.y;
  return lineCount * rows + (lineCount - 1) <= panel->height() - areaTop;
}

// The biggest size where the text fits standing still, with the lines as even as they go. False if none fits.
bool TextFeature::fitStill() {
  int widest = panel->width() - 2 * TEXT_MARGIN;
  for (TextSize tryThis : TEXT_SIZES) {
    if (!wrap(tryThis, widest)) continue;   // too big: try the next size

    // The narrowest width that needs no more lines
    // ("Cafe at / 10:30 -> room / 2" becomes "Cafe at / 10:30 -> / room 2")
    int count = lineCount, narrow = 1, wide = widest;
    while (narrow < wide) {
      int middle = (narrow + wide) / 2;
      if (wrap(tryThis, middle) && lineCount <= count) wide = middle;
      else narrow = middle + 1;
    }
    wrap(tryThis, wide);
    size = tryThis;
    return true;
  }
  return false;
}

void TextFeature::layout() {
  int w = panel->width(), h = panel->height() - areaTop;
  scrolling = alwaysScroll || !fitStill();
  if (scrolling) {
    size = TEXT_SCROLL_SIZE;
    lineCount = 1;
    lines[0] = {0, length};
    period = max(widthOf(0, length, size) + TEXT_SCROLL_GAP, w);
    top = areaTop + (h - 7 * size.y) / 2;   // capitals in the middle
    Serial.printf("Text: scrolling, %d pixels long\n", widthOf(0, length, size));
  } else {
    int rows = 8 * size.y;
    int gap = lineCount > 1 ? min((int)size.y, (h - lineCount * rows) / (lineCount - 1)) : 0;
    step = rows + gap;
    int height = lineCount * rows + (lineCount - 1) * gap;
    top = areaTop + constrain((h - height + size.y) / 2, 0, h - height);   // centre the capitals: the bottom row is for g, j, p, q, y
    Serial.printf("Text: %d line%s at size %dx%d\n", lineCount, lineCount == 1 ? "" : "s", size.x, size.y);
  }
}

// ---------------------------------------------------------------- drawing

void TextFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  delete[] columns;
  columns = new uint8_t[panel->width()];
  dirty = true;
}

void TextFeature::end() {
  panel = nullptr;
  delete[] columns;
  columns = nullptr;
}

// How far the text has moved: it waits TEXT_PAUSE_MS at the start, then moves one period, and again
int TextFeature::scrollOffset(uint32_t now) {
  uint32_t pixelsPerSecond = TEXT_SPEEDS[speed].pixelsPerSecond;
  uint32_t roundMs = TEXT_PAUSE_MS + period * 1000 / pixelsPerSecond;
  uint32_t ms = (now - scrollStart) % roundMs;
  return ms < TEXT_PAUSE_MS ? 0 : (ms - TEXT_PAUSE_MS) * pixelsPerSecond / 1000;
}

void TextFeature::update() {
  if (!panel) return;
  uint32_t now = millis();
  if (dirty) {
    dirty = false;
    layout();
    for (int y = areaTop; y < panel->height(); y++)   // clear the old text: only rows without new text,
      if (!rowHasText(y)) panel->drawFastHLine(0, y, panel->width(), 0);   // so nothing flickers
    scrollStart = now;
    shownOffset = -1;
  }

  int offset = scrolling ? scrollOffset(now) : 0;
  bool rainbowDue = color == TEXT_RAINBOW && now - paintedAt >= TEXT_FRAME_MS;
  if (offset == shownOffset && !rainbowDue) return;   // nothing new to show
  shownOffset = offset;
  paintedAt = now;
  paint(offset);
}

bool TextFeature::rowHasText(int y) {
  int rows = 8 * size.y;
  if (y < top) return false;
  if (scrolling) return y < top + rows;
  return (y - top) / step < lineCount && (y - top) % step < rows;
}

// Draws every line. Each band of rows is drawn whole, text and background, so it never flickers.
void TextFeature::paint(int offset) {
  int w = panel->width();
  for (int i = 0; i < lineCount; i++) {
    memset(columns, 0, w);
    if (scrolling) {
      for (int x = TEXT_MARGIN - offset; x < w; x += period) place(0, length, x);   // and the next round behind it
    } else {
      place(lines[i].start, lines[i].length, (w - widthOf(lines[i].start, lines[i].length, size)) / 2);
    }
    drawBand(top + i * step);
  }
}

// Puts the font columns of text[start, start + count), starting at panel column x, into columns[]
void TextFeature::place(int start, int count, int x) {
  int w = panel->width();
  for (int i = start; i < start + count && x < w; i++) {
    int first;
    int ink = inkWidth(text[i], first);
    bool space = text[i] == ' ' || text[i] == '\n';
    int advance = ((space ? TEXT_SPACE : ink) + TEXT_LETTER_GAP) * size.x;
    if (x + advance <= 0) { x += advance; continue; }   // left of the panel
    for (int c = 0; c < ink; c++) {
      uint8_t bits = font[text[i] * 5 + first + c];
      for (int k = 0; k < size.x; k++, x++)
        if (x >= 0 && x < w) columns[x] = bits;
    }
    x += (space ? TEXT_SPACE * size.x : 0) + TEXT_LETTER_GAP * size.x;
  }
}

// Writes every pixel of 8 font rows (8 * size.y panel rows) from columns[]
void TextFeature::drawBand(int bandTop) {
  int w = panel->width(), h = panel->height();
  for (int x = 0; x < w; x++) {
    for (int row = 0; row < 8; row++) {
      bool lit = columns[x] >> row & 1;
      for (int k = 0; k < size.y; k++) {
        int y = bandTop + row * size.y + k;
        if (y >= 0 && y < h) panel->drawPixel(x, y, lit ? colorAt(x, y) : 0);
      }
    }
  }
}

uint16_t TextFeature::colorAt(int x, int y) {
  if (color != TEXT_RAINBOW) return panel->color565(TEXT_COLORS[color].r, TEXT_COLORS[color].g, TEXT_COLORS[color].b);

  // Hue 0-1535 along the diagonal, moving with time: 6 steps of 256 (red, yellow, green, cyan, blue, magenta)
  int moved = paintedAt % TEXT_RAINBOW_MS * 1536 / TEXT_RAINBOW_MS;
  int hue = (((x + y) * 1536 / TEXT_RAINBOW_WIDTH - moved) % 1536 + 1536) % 1536;
  uint8_t up = hue % 256, down = 255 - up;
  switch (hue / 256) {
    case 0: return panel->color565(255, up, 0);
    case 1: return panel->color565(down, 255, 0);
    case 2: return panel->color565(0, 255, up);
    case 3: return panel->color565(0, down, 255);
    case 4: return panel->color565(up, 0, 255);
    default: return panel->color565(255, 0, down);
  }
}
