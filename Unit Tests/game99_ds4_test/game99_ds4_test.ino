/*
  Unit test: game 99 on the LED panel, played with the PS4 DualShock 4 over Bluetooth.
  The game on its own, without WiFi, the web page or the other features. In the firmware the game is played
  with the WiFi controller, because Bluetooth needs too much memory next to WiFi and the web page.

  Board: Tools > Board > esp32_bluepad32 > "ESP32 Dev Module" (Bluepad32 4.1.0), default partition scheme.
  Library: ESP32 HUB75 LED MATRIX PANEL DMA Display 3.1.3, the same as the firmware.
  The files in src/game are copies of ESP32/src/features/game (game.cpp, game.h, assets.h, map_data.h,
  font_data.h), because the Bluepad32 board can't include files from outside this folder.
  If the game changes, copy them again.

  How to play:
    1. Upload and open the Serial Monitor (115200). The panel shows PRESS PS.
    2. Press PS on the controller. The first time, pair it: hold SHARE + PS until the light bar flashes quickly.
       A controller used with a PS4 or a PC since then must be paired again.
    3. Left stick or D-pad: walk. Down: look down. X: jump. OPTIONS: pause. SHARE: new game.
  The light bar grows brighter with the coins and flashes for each new one. The controller rumbles when the
  player dies. The Serial Monitor shows the free memory and a speed line every 10 seconds:
    Speed: <n> frames/s, slowest frame <n> ms. Controller: <n> updates/s, longest wait <n> ms
  "longest wait" is the longest time without news from the controller. Over about 50 ms, the input feels late.

  Pass criteria:
  - The game starts on the panel, and walking, jumping, looking down, pause and new game all work.
  - The light bar flashes on a coin, and the controller rumbles when the player dies.
  - The player turns at once when the stick goes from left to right, and every X press jumps (also one
    pressed just before landing). The speed line's longest wait stays in the tens of ms, not hundreds.
  - After turning the controller off (hold PS for 10 s) and on again, the game continues where it was.
*/

#include <Bluepad32.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include "src/game/game.h"

// Same as ESP32/parameters.h (the Bluepad32 board can't include files from outside this folder)
#define PANEL_WIDTH   64
#define PANEL_HEIGHT  64
#define PANEL_CHAIN   1
#define BRIGHTNESS    64      // 0-255. About 25%, safe on our 5 V 2.4 A charger
#define PANEL_CLKPHASE false
#define PANEL_PINS {25, 26, 27, 14, 12, 13, 23, 19, 5, 17, 18, 4, 15, 16}   // R1 G1 B1 R2 G2 B2 A B C D E LAT OE CLK

#define FRAME_MS   16     // about 60 frames a second
#define STICK      128    // how far the left stick must be pushed (of 512) to walk or look down
#define JUMP_EARLY_MS 100 // X pressed this long before the player lands still jumps
#define FLASH_MS   150    // the light bar's flash for a new coin
#define RUMBLE_MS  250    // the rumble when the player dies

MatrixPanel_I2S_DMA *panel;
uint16_t *frame;   // the game draws here, then it goes to the panel
ControllerPtr pad = nullptr;
bool ready = false;   // the game has its memory
bool waitingShown = false;
uint32_t lastFrame = 0;
int coins = 0, deaths = 0;
uint32_t flashUntil = 0;
int lightShown = -1;   // the light bar's last brightness (-1: not set yet)

// The controller is read on every pass of loop() and while the frame goes to the panel, not only once a frame,
// so a short press is never missed. These keep the presses until the next frame uses them.
bool xWasDown = false, optionsWasDown = false, shareWasDown = false;
bool jumpWaiting = false;     // X was pressed: the next frames try to jump with it
uint32_t jumpPressedAt = 0;
bool jumpGiven = false;       // what the game got for X in the last frame
bool pauseWaiting = false, newGameWaiting = false;

// Speed check, printed every 10 s
uint32_t frames = 0, slowestFrame = 0, reports = 0, longestWait = 0, lastReport = 0;

void printMemory(const char *when) {
  Serial.printf("Memory (%s): %u KB free, biggest block %u KB, lowest so far %u KB\n", when,
                (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMaxAllocHeap() / 1024),
                (unsigned)(ESP.getMinFreeHeap() / 1024));
}

void showText(const char *top, const char *bottom, uint16_t color) {
  panel->clearScreen();
  panel->setTextColor(color);
  panel->setCursor((PANEL_WIDTH - 6 * (int)strlen(top)) / 2, 22);   // 6 px per character
  panel->print(top);
  panel->setCursor((PANEL_WIDTH - 6 * (int)strlen(bottom)) / 2, 34);
  panel->print(bottom);
}

void onConnected(ControllerPtr ctl) {
  if (pad) {
    Serial.println("Bluetooth: a second controller connected, ignoring it");
    return;
  }
  pad = ctl;
  lightShown = -1;   // set the light bar again
  lastFrame = millis();
  lastReport = 0;
  // Stop looking for other controllers: the search shares the radio with this one and makes its input late
  BP32.enableNewBluetoothConnections(false);
  Serial.printf("Bluetooth: %s connected, battery %d%%\n", ctl->getModelName().c_str(), ctl->battery() * 100 / 255);
}

void onDisconnected(ControllerPtr ctl) {
  if (ctl != pad) return;
  pad = nullptr;
  BP32.enableNewBluetoothConnections(true);   // look again, so it can come back
  Serial.println("Bluetooth: controller disconnected. Press PS to come back, the game waits.");
}

void newGame() {
  game_init(esp_random());   // a running game starts over (its memory stays)
  coins = deaths = 0;
  lightShown = -1;
  Serial.println("Game: new game");
}

// Light bar: dim to bright yellow with the coins (of 99), a short bright flash for a new one
void updateLightBar() {
  int level = millis() < flashUntil ? 255 : 20 + coins * 100 / 99;
  if (level == lightShown) return;   // only send changes: Bluetooth is slow
  lightShown = level;
  pad->setColorLED(level, level * 2 / 3, 0);
}

// Reads the controller's buttons and keeps the presses for the next frame
void pollController() {
  BP32.update();   // this can also connect or disconnect the controller
  if (!pad || !pad->hasData()) return;
  uint32_t now = millis();
  reports++;
  if (lastReport && now - lastReport > longestWait) longestWait = now - lastReport;
  lastReport = now;

  bool x = pad->a(), options = pad->miscStart(), share = pad->miscSelect();
  if (x && !xWasDown) {
    jumpWaiting = true;
    jumpPressedAt = now;
  }
  if (options && !optionsWasDown) pauseWaiting = true;
  if (share && !shareWasDown) newGameWaiting = true;
  xWasDown = x;
  optionsWasDown = options;
  shareWasDown = share;
}

void setup() {
  Serial.begin(115200);
  HUB75_I2S_CFG::i2s_pins pins = PANEL_PINS;
  HUB75_I2S_CFG cfg(PANEL_WIDTH, PANEL_HEIGHT, PANEL_CHAIN, pins);
  cfg.clkphase = PANEL_CLKPHASE;
  panel = new MatrixPanel_I2S_DMA(cfg);
  if (!panel->begin()) {
    Serial.println("The panel didn't start (not enough memory?)");
    while (true) delay(1000);
  }
  panel->setBrightness8(BRIGHTNESS);
  panel->setFont(nullptr);
  panel->setTextSize(1);
  panel->setTextWrap(false);

  BP32.setup(&onConnected, &onDisconnected);
  printMemory("after the panel and Bluetooth");

  frame = (uint16_t *)malloc(SCREEN_W * SCREEN_H * sizeof(uint16_t));
  ready = frame && game_init(esp_random());
  if (!ready) {
    showText("NO", "MEMORY", panel->color565(255, 40, 40));
    Serial.println("Game: not enough memory for the game");
  }
  printMemory("after the game started");
  Serial.println("Press PS on the controller (first time: hold SHARE + PS to pair).");
}

void loop() {
  pollController();
  if (!ready) return delay(100);

  if (!pad || !pad->isConnected()) {   // the game waits for the controller
    if (!waitingShown) showText("PRESS PS", "TO PLAY", panel->color565(90, 90, 110));
    waitingShown = true;
    return delay(10);
  }
  waitingShown = false;

  uint32_t now = millis();
  if (now - lastFrame < FRAME_MS) return;
  uint32_t gap = now - lastFrame;
  if (gap > 50) gap = 50;   // after a wait, don't jump ahead
  lastFrame = now;

  if (newGameWaiting) newGame();   // SHARE
  newGameWaiting = false;

  GameInput in = {};   // up does nothing: jumping is X, as with the WiFi controller
  uint8_t d = pad->dpad();
  in.left = (d & DPAD_LEFT) || pad->axisX() < -STICK;
  in.right = (d & DPAD_RIGHT) || pad->axisX() > STICK;
  in.down = (d & DPAD_DOWN) || pad->axisY() > STICK;
  // X: the game jumps when X goes down while the player stands. A press is given to the game as
  // down, up, down... for JUMP_EARLY_MS, so a short press, or one just before landing, still jumps.
  bool jump = xWasDown;
  if (jumpWaiting && now - jumpPressedAt <= JUMP_EARLY_MS) jump = !jumpGiven;
  else jumpWaiting = false;
  in.jump = jumpGiven = jump;
  in.pause = pauseWaiting || optionsWasDown;   // OPTIONS
  pauseWaiting = false;
  game_update(gap / 1000.0f, in);
  game_draw(frame);
  for (int y = 0; y < SCREEN_H; y++) {
    for (int x = 0; x < SCREEN_W; x++) panel->drawPixel(x, y, frame[y * SCREEN_W + x]);
    if (y % 16 == 15) pollController();   // don't wait for the whole frame to read the controller
  }
  frames++;
  if (millis() - now > slowestFrame) slowestFrame = millis() - now;
  if (!pad) return;   // it disconnected while the frame was sent

  if (game_coins() > coins) flashUntil = now + FLASH_MS;
  coins = game_coins();
  if (game_deaths() > deaths) pad->playDualRumble(0, RUMBLE_MS, 128, 255);
  deaths = game_deaths();
  updateLightBar();

  static uint32_t lastMemory = 0;
  if (now - lastMemory >= 10000) {
    uint32_t seconds = lastMemory ? (now - lastMemory) / 1000 : 0;
    lastMemory = now;
    printMemory("every 10 s");
    if (seconds)
      Serial.printf("Speed: %u frames/s, slowest frame %u ms. Controller: %u updates/s, longest wait %u ms\n",
                    (unsigned)(frames / seconds), (unsigned)slowestFrame, (unsigned)(reports / seconds),
                    (unsigned)longestWait);
    frames = slowestFrame = reports = longestWait = 0;
  }
}
