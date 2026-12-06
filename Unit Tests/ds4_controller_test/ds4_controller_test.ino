/*
  Unit test: PS4 DualShock 4 controller over Bluetooth (the LED matrix is not needed).
  Board: Tools > Board > esp32_bluepad32 > "ESP32 Dev Module" (Bluepad32 4.1.0).

  Prints a checklist in the Serial Monitor (115200) after every newly working item.
  To keep a record, copy the last checklist into a .txt file in this folder's results/ folder.
  Memory: shows about how much RAM Bluetooth and the controller take, using the board's baselines
  (copy them from ESP32/memory_baseline.h into the two BASELINE lines below). It's an estimate,
  because the Bluepad32 board package differs a little from the normal one.

  Pairing (first time only): hold SHARE + PS until the light bar flashes quickly. After that, PS is enough.
  Reconnect test: disconnect with a short BOOT press, or turn the controller off (hold PS for 10 s),
  then press PS to reconnect. Hold BOOT for 2 s to start the checklist over.
  Light bar and rumble: after every button passes, answer each question with ✕ = yes or ○ = no.
  If the ESP32 crashes and restarts, the checklist continues and counts the crash.

  Pass criteria:
  - Every item shows [✓].
  - Connection: crashes 0, and drops only when you turned the controller off yourself.
  - Sticks at rest (printed after connecting): both axes within ±60 of 0.

  If it fails:
  - Never connects
      -> pair again (SHARE + PS). A controller used with a PS4 or PC since then must be paired again.
  - Drops you didn't cause
      -> low battery (printed when it connects) or too far away.
  - Crashes, reconnect [✗]
      -> the ESP32 crashed while the controller reconnected (seen with Bluepad32 4.1.0 after a BOOT
         disconnect: "assert failed: btstack_run_loop_base_add_timer"). Try waiting 5 s before pressing PS.
  - A stick direction or L2 / R2 never passes
      -> push the stick / trigger all the way. If it still fails, the stick or trigger is worn.
  - Sticks at rest far from 0
      -> stick drift.
  - Touchpad never passes
      -> check that "Touchpad device connected" was printed after the controller connected.
  - Light bar or rumble [✗]
      -> some copy (non-Sony) controllers don't support them.
*/

#include <Bluepad32.h>
#include <esp_attr.h>
#include <esp_system.h>
#include <math.h>

// Same as ESP32/parameters.h. The Bluepad32 board can't include files from outside the sketch's folder.
#define BOOT_BUTTON    0

// Same as ESP32/memory_baseline.h, for the same reason (0 = not measured yet)
#define BASELINE_ESP32_KB  323
#define BASELINE_BLUEPAD32_KB  165

#define STICK_PUSH     400    // how far a stick must be pushed (of 512) to count a direction
#define TRIGGER_FULL   1000   // L2 / R2 value (of 1020) that counts as pressed all the way
#define REST_LIMIT     60     // stick values at rest must be within this distance of 0
#define LONG_PRESS_MS  2000   // hold BOOT this long to start over
#define LIGHT_STEP_MS  600    // time per colour in the light bar check
#define RUMBLE_MS      1000   // length of the rumble check

enum Group { G_CONNECTION, G_FACE, G_DPAD, G_SHOULDERS, G_LEFT, G_RIGHT, G_BUTTONS, G_TOUCHPAD, G_OUTPUTS, GROUP_COUNT };
const char *groupNames[GROUP_COUNT] = {
  "Connection", "Face", "D-pad", "Shoulders", "Left stick", "Right stick", "Buttons", "Touchpad", "Outputs"
};

enum Item {
  I_CONNECT, I_RECONNECT,
  I_CROSS, I_CIRCLE, I_SQUARE, I_TRIANGLE,
  I_UP, I_DOWN, I_LEFT, I_RIGHT,
  I_L1, I_R1, I_L2, I_R2,
  I_LS, I_L3 = I_LS + 8,      // left stick: 8 directions, then L3
  I_RS, I_R3 = I_RS + 8,      // right stick: 8 directions, then R3
  I_PS, I_SHARE, I_OPTIONS,
  I_TOUCH_CLICK, I_TOUCH_SWIPE,
  I_LIGHT_BAR, I_RUMBLE,
  ITEM_COUNT
};

struct ItemInfo { uint8_t group; const char *label; };
const ItemInfo items[ITEM_COUNT] = {
  {G_CONNECTION, "connect"}, {G_CONNECTION, "reconnect"},
  {G_FACE, "✕"}, {G_FACE, "○"}, {G_FACE, "□"}, {G_FACE, "△"},
  {G_DPAD, "↑"}, {G_DPAD, "↓"}, {G_DPAD, "←"}, {G_DPAD, "→"},
  {G_SHOULDERS, "L1"}, {G_SHOULDERS, "R1"}, {G_SHOULDERS, "L2"}, {G_SHOULDERS, "R2"},
  {G_LEFT, "↑"}, {G_LEFT, "↗"}, {G_LEFT, "→"}, {G_LEFT, "↘"},
  {G_LEFT, "↓"}, {G_LEFT, "↙"}, {G_LEFT, "←"}, {G_LEFT, "↖"}, {G_LEFT, "L3"},
  {G_RIGHT, "↑"}, {G_RIGHT, "↗"}, {G_RIGHT, "→"}, {G_RIGHT, "↘"},
  {G_RIGHT, "↓"}, {G_RIGHT, "↙"}, {G_RIGHT, "←"}, {G_RIGHT, "↖"}, {G_RIGHT, "R3"},
  {G_BUTTONS, "PS"}, {G_BUTTONS, "SHARE"}, {G_BUTTONS, "OPTIONS"},
  {G_TOUCHPAD, "click"}, {G_TOUCHPAD, "swipe"},
  {G_OUTPUTS, "light bar"}, {G_OUTPUTS, "rumble"},
};

enum Result { R_TODO, R_PASS, R_FAIL };
uint8_t result[ITEM_COUNT];
bool checklistChanged = false;
int drops = 0;     // disconnects not caused by BOOT
int crashes = 0;   // ESP32 restarts after a crash

// Kept in RTC memory, which survives a crash restart (but not EN or a power cut)
#define SAVE_MAGIC 0x44533402
RTC_NOINIT_ATTR uint32_t savedMagic;
RTC_NOINIT_ATTR uint8_t savedResult[ITEM_COUNT];
RTC_NOINIT_ATTR int32_t savedDrops, savedCrashes;
RTC_NOINIT_ATTR uint8_t savedWaitingReconnect;

// Light bar / rumble check, after all buttons work
enum Phase { TESTING, LIGHT_SHOW, LIGHT_ASK, RUMBLE_PLAY, RUMBLE_ASK, FINISHED };
Phase phase = TESTING;
uint32_t phaseStart = 0;
int lightStep = -1;

// Connected devices. With the touchpad enabled, a DS4 shows up as two: the gamepad and a "mouse".
ControllerPtr slots[BP32_MAX_GAMEPADS] = {};
bool slotReady[BP32_MAX_GAMEPADS] = {};
int gamepadSlot = -1;
bool bootDisconnect = false;     // BOOT asked for the disconnect
bool waitingReconnect = false;   // the controller disconnected and hasn't come back yet
uint32_t disconnectTime = 0;
uint32_t readyTime = 0;
bool restPrinted = true;
uint16_t prevButtons = 0;
uint16_t newPresses = 0;         // buttons pressed down since the last loop

void mark(int item) {
  if (result[item] != R_TODO) return;   // a failed item stays failed
  result[item] = R_PASS;
  checklistChanged = true;
}

void saveState() {
  memcpy(savedResult, result, sizeof(result));
  savedDrops = drops;
  savedCrashes = crashes;
  savedWaitingReconnect = waitingReconnect;
  savedMagic = SAVE_MAGIC;
}

// After a crash restart, continue the checklist and count the crash
void restoreAfterCrash() {
  esp_reset_reason_t reason = esp_reset_reason();
  bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
                 reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
  if (!crashed || savedMagic != SAVE_MAGIC) return;
  memcpy(result, savedResult, sizeof(result));
  drops = savedDrops;
  crashes = savedCrashes + 1;
  if (savedWaitingReconnect) result[I_RECONNECT] = R_FAIL;
  Serial.printf("\nWARNING: the ESP32 crashed and restarted%s. The checklist continues.\n",
                savedWaitingReconnect ? " while waiting for the controller to reconnect" : "");
}

int passedCount() {
  int n = 0;
  for (int i = 0; i < ITEM_COUNT; i++) if (result[i] == R_PASS) n++;
  return n;
}

bool inputsDone() {
  for (int i = I_CROSS; i <= I_TOUCH_SWIPE; i++) if (result[i] != R_PASS) return false;
  return true;
}

// About how much RAM Bluetooth and the controller take, from the board's baselines
void printMemory() {
  if (BASELINE_ESP32_KB == 0) {
    Serial.println("Memory       run Unit Tests/memory_baseline and fill in BASELINE_ESP32_KB at the top");
    return;
  }
  int freeKb = ESP.getFreeHeap() / 1024, lowestKb = ESP.getMinFreeHeap() / 1024;
  Serial.printf("Memory       Bluetooth + DS4 take about %d KB (at most %d KB) of the board's %d KB",
                BASELINE_ESP32_KB - freeKb, BASELINE_ESP32_KB - lowestKb, BASELINE_ESP32_KB);
  if (BASELINE_BLUEPAD32_KB > 0)
    Serial.printf(": Bluetooth %d KB + controller %d KB", BASELINE_ESP32_KB - BASELINE_BLUEPAD32_KB,
                  BASELINE_BLUEPAD32_KB - freeKb);
  Serial.println();
}

void printChecklist() {
  Serial.printf("\n===== CHECKLIST %d/%d =====\n", passedCount(), ITEM_COUNT);
  for (int g = 0; g < GROUP_COUNT; g++) {
    Serial.printf("%-12s", groupNames[g]);
    for (int i = 0; i < ITEM_COUNT; i++) {
      if (items[i].group != g) continue;
      const char *sign = result[i] == R_PASS ? "✓" : result[i] == R_FAIL ? "✗" : " ";
      Serial.printf(" [%s] %s ", sign, items[i].label);
    }
    if (g == G_CONNECTION) Serial.printf(" (drops: %d, crashes: %d)", drops, crashes);
    Serial.println();
  }
  printMemory();
  Serial.println("===========================");
}

void printSummary() {
  int failed = 0, todo = 0;
  for (int i = 0; i < ITEM_COUNT; i++) {
    if (result[i] == R_FAIL) failed++;
    if (result[i] == R_TODO) todo++;
  }
  Serial.printf("TEST COMPLETE: %d/%d passed", passedCount(), ITEM_COUNT);
  if (failed) Serial.printf(", %d failed", failed);
  if (todo) Serial.printf(", %d not tested yet", todo);
  Serial.println(".");
  if (result[I_RECONNECT] == R_TODO) Serial.println("Still to do: press BOOT, then PS, to test reconnecting.");
  if (crashes) Serial.printf("The ESP32 crashed %d time(s) during the test.\n", crashes);
  if (gamepadSlot >= 0) {
    if (failed || todo) slots[gamepadSlot]->setColorLED(255, 0, 0);
    else slots[gamepadSlot]->setColorLED(0, 255, 0);
  }
}

// Light bar goes from red to green as the buttons pass
void showProgress() {
  if (gamepadSlot < 0) return;
  int done = 0, total = 0;
  for (int i = I_CROSS; i <= I_TOUCH_SWIPE; i++) {
    total++;
    if (result[i] == R_PASS) done++;
  }
  slots[gamepadSlot]->setColorLED(255 - 255 * done / total, 255 * done / total, 0);
}

// Returns the checklist index 0-7 (↑ ↗ → ↘ ↓ ↙ ← ↖) of a pushed stick, or -1
int stickDirection(int x, int y) {
  if ((long)x * x + (long)y * y < (long)STICK_PUSH * STICK_PUSH) return -1;
  float angle = atan2f((float)-y, (float)x) * 180.0f / PI;   // 0 = right, 90 = up
  int sector = ((int)lroundf(angle / 45.0f) + 8) % 8;         // counter-clockwise from right
  return (2 - sector + 8) % 8;                                 // clockwise from up
}

void readGamepad(ControllerPtr c) {
  if (c->a()) mark(I_CROSS);
  if (c->b()) mark(I_CIRCLE);
  if (c->x()) mark(I_SQUARE);
  if (c->y()) mark(I_TRIANGLE);

  uint8_t d = c->dpad();
  if (d & DPAD_UP) mark(I_UP);
  if (d & DPAD_DOWN) mark(I_DOWN);
  if (d & DPAD_LEFT) mark(I_LEFT);
  if (d & DPAD_RIGHT) mark(I_RIGHT);

  if (c->l1()) mark(I_L1);
  if (c->r1()) mark(I_R1);
  if (c->brake() >= TRIGGER_FULL) mark(I_L2);
  if (c->throttle() >= TRIGGER_FULL) mark(I_R2);

  int dir = stickDirection(c->axisX(), c->axisY());
  if (dir >= 0) mark(I_LS + dir);
  if (c->thumbL()) mark(I_L3);
  dir = stickDirection(c->axisRX(), c->axisRY());
  if (dir >= 0) mark(I_RS + dir);
  if (c->thumbR()) mark(I_R3);

  if (c->miscSystem()) mark(I_PS);
  if (c->miscSelect()) mark(I_SHARE);
  if (c->miscStart()) mark(I_OPTIONS);
  if (c->miscCapture()) mark(I_TOUCH_CLICK);

  uint16_t b = c->buttons();
  newPresses |= b & ~prevButtons;
  prevButtons = b;
}

// The touchpad arrives as a separate "mouse" device
void readTouchpad(ControllerPtr c) {
  if (c->buttons()) mark(I_TOUCH_CLICK);
  if (c->deltaX() != 0 || c->deltaY() != 0) mark(I_TOUCH_SWIPE);
}

void gamepadReady(int s) {
  ControllerPtr c = slots[s];
  gamepadSlot = s;
  if (c->battery() > 0) Serial.printf("Battery: %d%%\n", c->battery() * 100 / 255);
  mark(I_CONNECT);
  if (waitingReconnect) {
    waitingReconnect = false;
    mark(I_RECONNECT);
    Serial.printf("Reconnected %.1f s after the disconnect.\n", (millis() - disconnectTime) / 1000.0f);
  }
  readyTime = millis();
  restPrinted = false;
  prevButtons = c->buttons();
  checklistChanged = true;   // print the checklist and update the light bar
}

void onConnected(ControllerPtr ctl) {
  for (int s = 0; s < BP32_MAX_GAMEPADS; s++) {
    if (slots[s] == nullptr) {
      slots[s] = ctl;
      slotReady[s] = false;
      Serial.printf("Bluetooth connected: %s\n", ctl->getModelName().c_str());
      return;
    }
  }
  Serial.println("Bluetooth: no free slot for another device, ignoring it.");
}

void onDisconnected(ControllerPtr ctl) {
  for (int s = 0; s < BP32_MAX_GAMEPADS; s++) {
    if (slots[s] != ctl) continue;
    slots[s] = nullptr;
    if (s != gamepadSlot) continue;
    gamepadSlot = -1;
    waitingReconnect = true;
    disconnectTime = millis();
    if (phase != FINISHED) phase = TESTING;
    if (bootDisconnect) {
      bootDisconnect = false;
      Serial.println("Disconnected by BOOT. Press PS on the controller to reconnect.");
    } else {
      drops++;
      checklistChanged = true;
      Serial.println("Controller disconnected (not by BOOT). Press PS to reconnect.");
    }
  }
}

void startOver() {
  for (int i = 0; i < ITEM_COUNT; i++) result[i] = R_TODO;
  if (gamepadSlot >= 0) result[I_CONNECT] = R_PASS;
  drops = 0;
  crashes = 0;
  phase = TESTING;
  checklistChanged = true;
  Serial.println("\nBOOT held: starting the checklist over.");
}

void disconnectController() {
  if (gamepadSlot < 0) {
    Serial.println("BOOT: no controller connected.");
    return;
  }
  Serial.println("BOOT: disconnecting the controller...");
  bootDisconnect = true;
  slots[gamepadSlot]->disconnect();
}

// BOOT: short press = disconnect, hold = start over (read every 20 ms to ignore contact bounce)
void checkBootButton() {
  static uint32_t lastRead = 0, downSince = 0;
  static bool wasDown = false;
  if (millis() - lastRead < 20) return;
  lastRead = millis();
  bool down = digitalRead(BOOT_BUTTON) == LOW;
  if (down && !wasDown) downSince = millis();
  if (!down && wasDown) {
    if (millis() - downSince >= LONG_PRESS_MS) startOver();
    else disconnectController();
  }
  wasDown = down;
}

void startLightShow() {
  Serial.println("\nLight bar check: watch the light bar on the controller.");
  phase = LIGHT_SHOW;
  phaseStart = millis();
  lightStep = -1;
}

void startRumble(ControllerPtr c) {
  Serial.println("\nRumble check: the controller vibrates for 1 second.");
  c->playDualRumble(0, RUMBLE_MS, 255, 255);
  phase = RUMBLE_PLAY;
  phaseStart = millis();
}

void setResult(int item, bool ok) {
  result[item] = ok ? R_PASS : R_FAIL;
  checklistChanged = true;
}

void updateOutputCheck() {
  uint16_t presses = newPresses;
  newPresses = 0;
  if (gamepadSlot < 0) return;
  ControllerPtr c = slots[gamepadSlot];

  switch (phase) {
    case TESTING:
      if (!inputsDone()) break;
      if (result[I_LIGHT_BAR] == R_TODO) startLightShow();
      else if (result[I_RUMBLE] == R_TODO) startRumble(c);
      break;
    case LIGHT_SHOW: {
      static const uint8_t colours[4][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
      int step = (millis() - phaseStart) / LIGHT_STEP_MS;
      if (step >= 4) {
        Serial.println("Did it show red, green, blue, then white?   ✕ = yes   ○ = no   △ = again");
        phase = LIGHT_ASK;
      } else if (step != lightStep) {
        lightStep = step;
        c->setColorLED(colours[step][0], colours[step][1], colours[step][2]);
      }
      break;
    }
    case LIGHT_ASK:
      if (presses & BUTTON_Y) startLightShow();
      else if (presses & (BUTTON_A | BUTTON_B)) {
        setResult(I_LIGHT_BAR, presses & BUTTON_A);
        if (result[I_RUMBLE] == R_TODO) startRumble(c);
        else phase = FINISHED;
      }
      break;
    case RUMBLE_PLAY:
      if (millis() - phaseStart >= RUMBLE_MS + 200) {
        Serial.println("Did you feel it?   ✕ = yes   ○ = no   △ = again");
        phase = RUMBLE_ASK;
      }
      break;
    case RUMBLE_ASK:
      if (presses & BUTTON_Y) startRumble(c);
      else if (presses & (BUTTON_A | BUTTON_B)) {
        setResult(I_RUMBLE, presses & BUTTON_A);
        phase = FINISHED;
      }
      break;
    case FINISHED:
      break;
  }
}

void printRestValues() {
  if (restPrinted || gamepadSlot < 0 || millis() - readyTime < 1000) return;
  restPrinted = true;
  ControllerPtr c = slots[gamepadSlot];
  int lx = c->axisX(), ly = c->axisY(), rx = c->axisRX(), ry = c->axisRY();
  bool ok = abs(lx) <= REST_LIMIT && abs(ly) <= REST_LIMIT && abs(rx) <= REST_LIMIT && abs(ry) <= REST_LIMIT;
  Serial.printf("Sticks at rest: L(%d, %d)  R(%d, %d)  %s\n", lx, ly, rx, ry,
                ok ? "OK" : "- if you weren't touching them, this is stick drift");
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);

  BP32.setup(&onConnected, &onDisconnected);
  BP32.enableVirtualDevice(true);   // report the touchpad (as a second "mouse" device)

  Serial.println("\nDS4 controller unit test");
  Serial.println("Pair: hold SHARE + PS until the light bar flashes quickly (first time only). Later, PS is enough.");
  Serial.println("Press every button, push both sticks in all 8 directions, press L2 / R2 all the way,");
  Serial.println("click and swipe the touchpad. BOOT: short press = disconnect, hold 2 s = start over.");
  restoreAfterCrash();
  saveState();
  printChecklist();
}

void loop() {
  BP32.update();
  checkBootButton();

  for (int s = 0; s < BP32_MAX_GAMEPADS; s++) {
    ControllerPtr c = slots[s];
    if (c == nullptr || !c->isConnected() || !c->hasData()) continue;
    if (c->isGamepad()) {
      if (!slotReady[s]) {
        slotReady[s] = true;
        gamepadReady(s);
      }
      readGamepad(c);
    } else if (c->isMouse()) {
      if (!slotReady[s]) {
        slotReady[s] = true;
        Serial.println("Touchpad device connected.");
      }
      readTouchpad(c);
    }
  }

  printRestValues();
  updateOutputCheck();

  if (checklistChanged) {
    checklistChanged = false;
    printChecklist();
    if (phase == TESTING) showProgress();
    if (phase == FINISHED) printSummary();
  }
  saveState();
  delay(10);
}
