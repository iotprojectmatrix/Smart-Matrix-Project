#include <Arduino.h>
#include <LittleFS.h>
#include <esp_app_desc.h>
#include "GameFeature.h"
#include "game.h"
#include "../../controller/ControllerLink.h"
#include "../../BoardStatus.h"

#define FRAME_MS   16    // about 60 frames a second, like the original
#define STICK      200   // how far the joystick must go (of 512) to count
#define BLINK_ON   120   // a coin blinks the LEDs yellow twice: on, off, on (ms)
#define BLINK_OFF  100
#define SAVE_PATH  "/game/save.bin"
#define SAVE_TEMP  "/game/save.tmp"   // written first, so a power cut can't break the last good save
#define ID_SIZE    32                 // the firmware's fingerprint (SHA-256 of the program)

static const uint8_t YELLOW[3] = {255, 170, 0};

static bool writeFile(const void *data, size_t size, void *file) {
  return ((File *)file)->write((const uint8_t *)data, size) == size;
}

static bool readFile(void *data, size_t size, void *file) {
  return ((File *)file)->read((uint8_t *)data, size) == size;
}

// Which firmware is running: a save only fits the firmware that wrote it.
// (Not esp_app_get_elf_sha256(): on this core it fills only 8 characters and leaves the rest of the buffer as it was.)
static const uint8_t *firmwareId() {
  return esp_app_get_description()->app_elf_sha256;
}

static String storageUse() {
  return String(LittleFS.usedBytes() / 1024) + " of " + String(LittleFS.totalBytes() / 1024) + " KB used";
}

bool GameFeature::save() {
  boardStatusStep("saving the game");
  uint32_t start = millis();
  const char *why = nullptr;
  File file = LittleFS.open(SAVE_TEMP, FILE_WRITE, true);
  if (!file) why = "can't create the file";
  else if (file.write(firmwareId(), ID_SIZE) != ID_SIZE || !game_save(writeFile, &file)) why = "writing failed";
  size_t bytes = file ? file.size() : 0;
  file.close();
  if (!why) {
    LittleFS.remove(SAVE_PATH);
    if (!LittleFS.rename(SAVE_TEMP, SAVE_PATH)) why = "renaming the file failed";
  }
  if (!why) {
    Serial.printf("Game: saved (%u KB, %u ms)\n", (unsigned)(bytes / 1024), (unsigned)(millis() - start));
    return true;
  }
  LittleFS.remove(SAVE_TEMP);
  boardStatusProblem(String("Game not saved: ") + why + " (" + storageUse() + ")");
  return false;
}

// Continues the saved game, if there is one from this firmware. The Serial Monitor says why not.
bool GameFeature::load() {
  if (!LittleFS.exists(SAVE_PATH)) {
    Serial.println("Game: no saved game, starting a new one");
    boardStatusStep("playing a new game");
    return false;
  }
  boardStatusStep("loading the saved game");
  uint32_t start = millis();
  const char *why = nullptr;
  uint8_t saved[ID_SIZE];
  File file = LittleFS.open(SAVE_PATH, FILE_READ);
  size_t bytes = file ? file.size() : 0;
  if (!file) why = "can't open the save";
  else if (bytes != ID_SIZE + game_save_size()) why = "the save has the wrong size";
  else if (file.read(saved, ID_SIZE) != ID_SIZE) why = "reading the save failed";
  else if (memcmp(saved, firmwareId(), ID_SIZE) != 0) why = "the save is from another firmware upload";
  else if (!game_load(readFile, &file)) why = "the save doesn't fit this game";
  file.close();
  if (!why) {
    Serial.printf("Game: continuing the saved game (%u KB, %u ms)\n", (unsigned)(bytes / 1024), (unsigned)(millis() - start));
    boardStatusStep("playing a continued saved game");
    return true;
  }
  Serial.printf("Game: %s (%u bytes), starting a new game\n", why, (unsigned)bytes);
  LittleFS.remove(SAVE_PATH);
  game_init(esp_random());   // undo a half-loaded save
  boardStatusStep("playing a new game");
  return false;
}

void GameFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  frame = (uint16_t *)malloc(SCREEN_W * SCREEN_H * sizeof(uint16_t));
  if (!frame || !game_init(esp_random())) {
    end();
    showText(panel, "NO MEMORY");
    boardStatusProblem("Game not started: the board is low on memory (" + String(ESP.getFreeHeap() / 1024) +
                       " KB free, biggest block " + String(ESP.getMaxAllocHeap() / 1024) +
                       " KB; the game needs about 55 KB in pieces of up to 8 KB)");
    return;
  }
  load();
  running = true;
  waiting = false;
  coins = -1;
  deaths = game_deaths();
  blinkStart = 0;
  blinkShown = -1;
  lastFrame = millis();
}

void GameFeature::newGame() {
  LittleFS.remove(SAVE_PATH);
  if (!running) return;   // the next start is a new game
  game_init(esp_random());
  coins = -1;
  deaths = 0;
  Serial.println("Game: new game (the New game button)");
  boardStatusStep("playing a new game");
}

// Two lines in the middle of the panel
void GameFeature::showWaiting() {
  panel->clearScreen();
  panel->setFont(nullptr);
  panel->setTextSize(1);
  panel->setTextColor(panel->color565(255, 255, 255));
  const char *lines[] = {"TURN ON", "CONTROLLER"};
  for (int i = 0; i < 2; i++) {
    panel->setCursor((panel->width() - 6 * (int)strlen(lines[i])) / 2, 22 + 12 * i);
    panel->print(lines[i]);
  }
}

// The LEDs fill up yellow on the way to 99 coins (blink = all of them, or none)
void GameFeature::showCoinLeds(int blink) {
  uint8_t leds[CONTROLLER_LED_COUNT][3] = {};
  int lit = blink == 1 ? CONTROLLER_LED_COUNT : blink == 0 ? 0 : coins * CONTROLLER_LED_COUNT / 99;
  for (int i = 0; i < lit; i++) memcpy(leds[i], YELLOW, 3);
  controllerSetLeds(leds);
}

// A new coin blinks all the LEDs yellow: on, off, on, then back to how many coins there are
void GameFeature::updateBlink() {
  if (!blinkStart) return;
  uint32_t t = millis() - blinkStart;
  int on = t < BLINK_ON ? 1 : t < BLINK_ON + BLINK_OFF ? 0 : t < 2 * BLINK_ON + BLINK_OFF ? 1 : -1;
  if (on == -1) blinkStart = 0;
  if (on == blinkShown) return;
  blinkShown = on;
  showCoinLeds(on);
}

// The controller shows the coins on its screen and LEDs, and buzzes when the player dies
void GameFeature::updateController() {
  if (game_coins() != coins) {
    bool collected = coins >= 0 && game_coins() > coins;
    coins = game_coins();
    char text[16];
    snprintf(text, sizeof(text), "%d/99", coins);
    controllerSetText(text);
    if (collected) {
      blinkStart = millis();
      if (!blinkStart) blinkStart = 1;
      blinkShown = -2;   // send the first step now
    } else if (!blinkStart) showCoinLeds(-1);
  }
  updateBlink();
  if (game_deaths() != deaths) {
    deaths = game_deaths();
    controllerVibrate(250);
  }
}

void GameFeature::update() {
  if (!running || millis() - lastFrame < FRAME_MS) return;
  uint32_t gap = millis() - lastFrame;
  lastFrame = millis();
  if (gap > 50) gap = 50;   // after a pause, don't jump ahead

  if (!controllerConnected()) {
    if (!waiting) showWaiting();
    waiting = true;
    return;
  }
  waiting = false;

  ControllerState pad = controllerState();
  GameInput in = {};   // joystick up does nothing: jumping is the yellow key
  in.left = pad.joyX < -STICK;
  in.right = pad.joyX > STICK;
  in.down = pad.joyY > STICK;
  in.jump = pad.buttons & BTN_KEY1;    // yellow
  in.pause = pad.buttons & BTN_KEY2;   // red
  in.mute = pad.buttons & BTN_STICK;   // no sound yet
  game_update(gap / 1000.0f, in);
  game_draw(frame);
  for (int y = 0; y < SCREEN_H; y++)
    for (int x = 0; x < SCREEN_W; x++) panel->drawPixel(x, y, frame[y * SCREEN_W + x]);
  updateController();
}

void GameFeature::end() {
  if (running) save();
  running = false;
  game_free();
  free(frame);
  frame = nullptr;
  controllerSetText("");
  uint8_t off[CONTROLLER_LED_COUNT][3] = {};
  controllerSetLeds(off);
}
