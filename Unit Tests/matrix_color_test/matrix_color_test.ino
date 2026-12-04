/*
  Unit test: 64x64 LED matrix.
  Cycles full-screen colours, 4 moving colour bands, then a row sweep and a column sweep, forever.
  BOOT button: pause / continue. Serial Monitor (115200) prints the current step.

  Pass criteria:
  - Each colour: all 4096 pixels show it evenly. No dark, stuck or wrong-coloured pixels, no flicker.
  - Black: no pixel stays lit.
  - Bands: 4 straight stripes (red, green, blue, white), 16 rows each, moving down one row at a time
    and wrapping around to the top. Every row shows all 4 colours.
  - Row sweep: one line moving through all 64 rows. Never two lines at once, no skipped rows.
  - Column sweep: one line moving through all 64 columns.

  If it fails:
  - Only red works, or green and blue are weak
      -> the panel power cable isn't plugged into the charger.
  - One colour missing on the top half only (or the bottom half only)
      -> that colour's wire: R1 / G1 / B1 (top) or R2 / G2 / B2 (bottom).
  - Picture repeated 1, 2, 4, 8 or 16 rows apart, or two lines at once in the row sweep
      -> row address wire A, B, C, D or E respectively (E = GPIO 18).
  - Single dark pixel, or a pixel that never turns off
      -> a damaged LED on the panel.
  - Flicker or the ESP32 restarting during WHITE
      -> power too weak: lower BRIGHTNESS in ESP32/parameters.h.
  - Column sweep: stray pixels next to the line, or parts of the line in the wrong colour
      -> data timing: check PANEL_CLKPHASE in ESP32/parameters.h (false for our panel),
         then try the cfg.i2sspeed line in setup().
  - Garbage on every step
      -> panel driver chip: try cfg.driver in setup().
*/

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include "../../ESP32/parameters.h"

#define STEP_MS       3000   // time per full-screen colour
#define MOVE_STEP_MS  50     // time per one-row / one-column move in the bands and sweeps

enum StepKind { SOLID, BANDS, ROW_SWEEP, COLUMN_SWEEP };

struct TestStep {
  StepKind kind;
  const char *name;
  uint8_t r, g, b;
  const char *expect;
};

const TestStep steps[] = {
  { SOLID, "RED",     255,   0,   0, "every pixel red" },
  { SOLID, "GREEN",     0, 255,   0, "every pixel green" },
  { SOLID, "BLUE",      0,   0, 255, "every pixel blue" },
  { SOLID, "WHITE",   255, 255, 255, "every pixel white (no pink, yellow or blue tint)" },
  { SOLID, "YELLOW",  255, 255,   0, "every pixel yellow" },
  { SOLID, "CYAN",      0, 255, 255, "every pixel cyan" },
  { SOLID, "MAGENTA", 255,   0, 255, "every pixel magenta" },
  { SOLID, "BLACK",     0,   0,   0, "every pixel off" },
  { BANDS, "BANDS",     0,   0,   0, "red, green, blue, white stripes moving down" },
  { ROW_SWEEP, "ROW SWEEP", 255, 255, 255, "one white line moving down" },
  { COLUMN_SWEEP, "COLUMN SWEEP", 255, 255, 255, "one white line moving right" },
};
const int STEP_COUNT = sizeof(steps) / sizeof(steps[0]);

MatrixPanel_I2S_DMA *display = nullptr;

int currentStep = -1;
int round_ = 0;
uint32_t stepElapsed = 0;   // ms in the current step, pauses not counted
int lastPos = -1;
bool paused = false;

uint32_t stepDuration(int i) {
  if (steps[i].kind == SOLID) return STEP_MS;
  if (steps[i].kind == COLUMN_SWEEP) return PANEL_WIDTH * MOVE_STEP_MS;
  return PANEL_HEIGHT * MOVE_STEP_MS;   // bands and row sweep move one row at a time
}

void drawStep(int i) {
  const TestStep &s = steps[i];
  if (s.kind == SOLID) {
    display->fillScreenRGB888(s.r, s.g, s.b);
    return;
  }

  // Moving steps: redraw only when the position has changed
  int last = (s.kind == COLUMN_SWEEP ? PANEL_WIDTH : PANEL_HEIGHT) - 1;
  int pos = stepElapsed / MOVE_STEP_MS;
  if (pos > last) pos = last;
  if (pos == lastPos) return;
  int oldPos = lastPos;
  lastPos = pos;

  if (s.kind == BANDS) {
    uint16_t colors[4] = {display->color565(255, 0, 0), display->color565(0, 255, 0),
                          display->color565(0, 0, 255), display->color565(255, 255, 255)};
    for (int y = 0; y < PANEL_HEIGHT; y++) {
      int band = ((y - pos + PANEL_HEIGHT) % PANEL_HEIGHT) / (PANEL_HEIGHT / 4);
      display->drawFastHLine(0, y, PANEL_WIDTH, colors[band]);
    }
  } else {
    // Erase only the old line, so the panel is never blank between moves
    uint16_t c = display->color565(s.r, s.g, s.b);
    if (oldPos < 0) display->clearScreen();
    if (s.kind == ROW_SWEEP) {
      if (oldPos >= 0) display->drawFastHLine(0, oldPos, PANEL_WIDTH, 0);
      display->drawFastHLine(0, pos, PANEL_WIDTH, c);
    } else {
      if (oldPos >= 0) display->drawFastVLine(oldPos, 0, PANEL_HEIGHT, 0);
      display->drawFastVLine(pos, 0, PANEL_HEIGHT, c);
    }
  }
}

void startStep(int i) {
  currentStep = i;
  stepElapsed = 0;
  lastPos = -1;
  if (i == 0) {
    round_++;
    Serial.printf("\n--- Round %d ---\n", round_);
  }
  Serial.printf("Step %2d/%d  %-12s expect: %s\n", i + 1, STEP_COUNT, steps[i].name, steps[i].expect);
  drawStep(i);
}

// Each BOOT press toggles pause (debounced)
void checkPauseButton() {
  static bool lastReading = HIGH, stableState = HIGH;
  static uint32_t lastChange = 0;
  bool reading = digitalRead(BOOT_BUTTON);
  if (reading != lastReading) {
    lastChange = millis();
    lastReading = reading;
  }
  if (millis() - lastChange > 30 && reading != stableState) {
    stableState = reading;
    if (stableState == LOW) {
      paused = !paused;
      Serial.println(paused ? "Paused" : "Running");
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);

  HUB75_I2S_CFG::i2s_pins pins = PANEL_PINS;
  HUB75_I2S_CFG cfg(PANEL_WIDTH, PANEL_HEIGHT, PANEL_CHAIN, pins);
  cfg.clkphase = PANEL_CLKPHASE;
  // cfg.i2sspeed = HUB75_I2S_CFG::HZ_8M;   // slower data clock (default 10 MHz), see "If it fails"
  // cfg.driver = HUB75_I2S_CFG::FM6126A;

  display = new MatrixPanel_I2S_DMA(cfg);
  if (!display->begin()) {
    Serial.println("FAIL: the panel driver could not start");
    while (true) delay(1000);
  }
  display->setBrightness8(BRIGHTNESS);
  display->clearScreen();
  startStep(0);
}

void loop() {
  static uint32_t lastTick = millis();
  uint32_t now = millis();
  uint32_t delta = now - lastTick;
  lastTick = now;

  checkPauseButton();
  if (!paused) stepElapsed += delta;

  // A solid colour stays on the panel by itself; moving steps must be redrawn as they move
  if (stepElapsed >= stepDuration(currentStep)) startStep((currentStep + 1) % STEP_COUNT);
  else if (steps[currentStep].kind != SOLID) drawStep(currentStep);

  delay(5);
}
