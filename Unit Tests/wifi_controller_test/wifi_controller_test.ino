/*
  Unit test: the WiFi controller (CS-NETA-WiFi board) talking to our display ESP32 with ESP-NOW.
  First upload Controller/controller_firmware to the controller, then this sketch to the display
  ESP32 (ESP32 Dev Module). The LED matrix is not needed.

  Prints a checklist in the Serial Monitor (115200) after every newly working item, and a "Now:" line
  with what the controller reads at that moment (joystick, tilt, keys) whenever it changes.
  The Memory line shows how much RAM WiFi + ESP-NOW take on the display ESP32 (now, and at most),
  out of the board's free memory in ESP32/memory_baseline.h.
  To keep a record, copy the last checklist and the TEST COMPLETE line into a .txt file.

  Reconnect test: press BOOT (it restarts the controller), or switch the controller off and on.
  Hold BOOT for 2 s to start the checklist over.
  LEDs, vibration and screen: after every input passes, answer each question on the controller:
  KEY1 (yellow) = yes, KEY2 (red) = no, joystick press = show it again.

  Pass criteria:
  - Every item shows [✓].
  - Link, with the controller about 1 m away: lost below 2%, round trip below 30 ms.
  - Drops: 0, except when you switched the controller off yourself.

  If it fails:
  - Never connects
      -> is the controller on, with controller_firmware uploaded? Its screen shows SEARCHING... until
         this sketch answers. Both use CONTROLLER_CHANNEL from ESP32/controller_protocol.h.
  - Joystick arrows the wrong way round (compare the "Now:" lines with what you do)
      -> INVERT_X / INVERT_Y at the top of controller_firmware.
  - Tilt arrows the wrong way round
      -> TILT_SWAP_XY / INVERT_TILT_X / INVERT_TILT_Y at the top of controller_firmware.
  - Tilt never passes
      -> the controller's screen shows NO MPU6050: check that the sensor board is seated.
  - KEY2 never passes
      -> KEY2_PIN in controller_firmware (9 on our board).
  - Many lost messages or a long round trip
      -> move closer, or try channel 6 or 11 in ESP32/controller_protocol.h (upload both again).
*/

#include <WiFi.h>
#include <esp_now.h>
#include <math.h>
#include "../../ESP32/parameters.h"
#include "../../ESP32/controller_protocol.h"
#include "../../ESP32/memory_baseline.h"

#define STICK_PUSH      400     // how far the joystick must be pushed (of 512) to count a direction
#define TILT_G          0.5f    // tilt that counts, in g (0.5 g = about 30 degrees)
#define LOST_MS         1000    // no message for this long = controller lost
#define COMMAND_MS      100     // commands to the controller, 10 a second
#define STATS_MS        5000    // link numbers are measured over this window
#define LONG_PRESS_MS   2000    // hold BOOT this long to start over
#define LED_STEP_MS     500     // time per step in the LED check
#define VIBRATE_MS      1000    // length of the vibration check

enum Group { G_CONNECTION, G_KEYS, G_JOYSTICK, G_TILT, G_OUTPUTS, GROUP_COUNT };
const char *groupNames[GROUP_COUNT] = {"Connection", "Keys", "Joystick", "Tilt", "Outputs"};

enum Item {
  I_CONNECT, I_RECONNECT,
  I_KEY1, I_KEY2, I_PRESS,
  I_JOY, I_TILT_LEFT = I_JOY + 8,   // joystick: 8 directions
  I_TILT_RIGHT, I_TILT_UP, I_TILT_DOWN,
  I_LEDS, I_VIBRATION, I_SCREEN,
  ITEM_COUNT
};

struct ItemInfo { uint8_t group; const char *label; };
const ItemInfo items[ITEM_COUNT] = {
  {G_CONNECTION, "connect"}, {G_CONNECTION, "reconnect"},
  {G_KEYS, "KEY1 yellow"}, {G_KEYS, "KEY2 red"}, {G_KEYS, "stick press"},
  {G_JOYSTICK, "↑"}, {G_JOYSTICK, "↗"}, {G_JOYSTICK, "→"}, {G_JOYSTICK, "↘"},
  {G_JOYSTICK, "↓"}, {G_JOYSTICK, "↙"}, {G_JOYSTICK, "←"}, {G_JOYSTICK, "↖"},
  {G_TILT, "←"}, {G_TILT, "→"}, {G_TILT, "↑"}, {G_TILT, "↓"},
  {G_OUTPUTS, "LEDs"}, {G_OUTPUTS, "vibration"}, {G_OUTPUTS, "screen"},
};

enum Result { R_TODO, R_PASS, R_FAIL };
uint8_t result[ITEM_COUNT];
bool checklistChanged = false;
int drops = 0;

// Messages from the controller, written by the WiFi task
portMUX_TYPE rxLock = portMUX_INITIALIZER_UNLOCKED;
ControllerState rxState;
uint8_t rxMac[6];
volatile bool rxNew = false;
volatile uint32_t rxTime = 0;
volatile bool controllerKnown = false;
uint8_t controllerMac[6];
// Link counters for the current window, also written by the WiFi task (always under rxLock)
uint32_t winReceived = 0, winLost = 0;
int32_t winRssiSum = 0;
uint32_t lastBootIdSeen = 0;
uint16_t lastSeqSeen = 0;
uint32_t otherControllers = 0;

// Link numbers of the last finished window
float statRate = -1, statLoss = 0;
int statRtt = -1, statRssi = 0;
uint32_t rttSum = 0, rttCount = 0;

ControllerState st = {};          // latest state, used by loop()
bool connected = false;
uint32_t controllerBootId = 0;
bool expectRestart = false;       // BOOT asked the controller to restart
bool waitingReconnect = false;
uint32_t lostTime = 0;
uint8_t prevButtons = 0, presses = 0;
uint32_t freeBeforeRadio = 0;    // free memory before WiFi and ESP-NOW started

// Commands
uint16_t pingId = 0;
uint32_t pingSentAt[32];
uint16_t lastEcho = 0;
uint8_t vibrateId = 0, restartId = 0;
uint8_t ledColours[CONTROLLER_LED_COUNT][3];
char screenText[16] = "";
int screenCode = 0;

// LED / vibration / screen check, after all inputs work
enum Phase { TESTING, LED_SHOW, LED_ASK, VIBRATE_PLAY, VIBRATE_ASK, SCREEN_ASK, FINISHED };
Phase phase = TESTING;
uint32_t phaseStart = 0;

void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(ControllerState)) return;
  ControllerState s;
  memcpy(&s, data, sizeof(s));
  if (s.magic != CONTROLLER_MAGIC) return;
  portENTER_CRITICAL(&rxLock);
  if (controllerKnown && memcmp(info->src_addr, controllerMac, 6) != 0) {
    otherControllers++;
  } else {
    if (s.bootId == lastBootIdSeen) {
      uint16_t gap = s.seq - lastSeqSeen;
      if (gap > 1 && gap < 1000) winLost += gap - 1;
    }
    lastBootIdSeen = s.bootId;
    lastSeqSeen = s.seq;
    winReceived++;
    winRssiSum += info->rx_ctrl->rssi;
    rxState = s;
    memcpy(rxMac, info->src_addr, 6);
    rxNew = true;
    rxTime = millis();
  }
  portEXIT_CRITICAL(&rxLock);
}

void mark(int item) {
  if (result[item] != R_TODO) return;   // a failed item stays failed
  result[item] = R_PASS;
  checklistChanged = true;
}

void setResult(int item, bool ok) {
  result[item] = ok ? R_PASS : R_FAIL;
  checklistChanged = true;
}

int passedCount() {
  int n = 0;
  for (int i = 0; i < ITEM_COUNT; i++) if (result[i] == R_PASS) n++;
  return n;
}

bool inputsDone() {
  for (int i = I_KEY1; i <= I_TILT_DOWN; i++) if (result[i] != R_PASS) return false;
  return true;
}

void printLink() {
  if (statRate < 0) {
    Serial.print("link: measuring...");
    return;
  }
  Serial.printf("%.0f messages/s, lost %.1f%%, round trip ", statRate, statLoss);
  if (statRtt >= 0) Serial.printf("%d ms", statRtt);
  else Serial.print("-");
  Serial.printf(", signal %d dBm", statRssi);
}

// How much RAM WiFi + ESP-NOW take: now, and at most since they started
void printMemory() {
  uint32_t now = ESP.getFreeHeap(), lowest = ESP.getMinFreeHeap();
  uint32_t used = freeBeforeRadio > now ? freeBeforeRadio - now : 0;
  uint32_t most = freeBeforeRadio > lowest ? freeBeforeRadio - lowest : 0;
  Serial.printf("Memory       WiFi + ESP-NOW take %u KB (at most %u KB)", (unsigned)(used / 1024), (unsigned)(most / 1024));
  if (BASELINE_ESP32_KB > 0) Serial.printf(" of the board's %d KB", BASELINE_ESP32_KB);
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
    if (g == G_CONNECTION) Serial.printf(" (drops: %d)", drops);
    Serial.println();
  }
  Serial.print("Link         ");
  printLink();
  Serial.println();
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
  if (result[I_RECONNECT] == R_TODO) Serial.println("Still to do: press BOOT, or switch the controller off and on, to test reconnecting.");
}

// What the controller's LEDs show while testing: green for progress, dim red for the rest
void showProgressLeds() {
  int done = 0, total = 0;
  for (int i = I_KEY1; i <= I_TILT_DOWN; i++) {
    total++;
    if (result[i] == R_PASS) done++;
  }
  int lit = done * CONTROLLER_LED_COUNT / total;
  for (int i = 0; i < CONTROLLER_LED_COUNT; i++) {
    ledColours[i][0] = i < lit ? 0 : 60;
    ledColours[i][1] = i < lit ? 255 : 0;
    ledColours[i][2] = 0;
  }
}

void setAllLeds(uint8_t r, uint8_t g, uint8_t b) {
  for (int i = 0; i < CONTROLLER_LED_COUNT; i++) {
    ledColours[i][0] = r;
    ledColours[i][1] = g;
    ledColours[i][2] = b;
  }
}

bool addPeer(const uint8_t *mac) {
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = CONTROLLER_CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  return esp_now_add_peer(&peer) == ESP_OK;
}

void sendCommand() {
  ControllerCommand c = {};
  c.magic = CONTROLLER_MAGIC;
  c.pingId = ++pingId;
  pingSentAt[pingId % 32] = millis();
  memcpy(c.leds, ledColours, sizeof(c.leds));
  c.vibrateId = vibrateId;
  c.vibrateMs = VIBRATE_MS;
  c.restartId = restartId;
  strncpy(c.text, screenText, sizeof(c.text) - 1);
  esp_now_send(controllerMac, (uint8_t *)&c, sizeof(c));
}

// Returns 0-7 (↑ ↗ → ↘ ↓ ↙ ← ↖) for a pushed joystick, or -1
int stickDirection(int x, int y) {
  if ((long)x * x + (long)y * y < (long)STICK_PUSH * STICK_PUSH) return -1;
  float angle = atan2f((float)-y, (float)x) * 180.0f / PI;   // 0 = right, 90 = up
  int sector = ((int)lroundf(angle / 45.0f) + 8) % 8;         // counter-clockwise from right
  return (2 - sector + 8) % 8;                                 // clockwise from up
}

// Returns 0-3 (← → ↑ ↓) for a tilt of at least `g`, or -1
int tiltDirection(int x, int y, float g) {
  int limit = (int)(g * 16384);
  if (abs(x) < limit && abs(y) < limit) return -1;
  if (abs(x) >= abs(y)) return x < 0 ? 0 : 1;
  return y > 0 ? 2 : 3;
}

// Prints what the controller reads right now, whenever it changes
void printNow() {
  static int lastJoy = -1, lastTilt = -1, lastKeys = 0;
  // A little hysteresis, so the line doesn't flicker at the edge
  int joy = stickDirection(st.joyX, st.joyY);
  long r2 = (long)st.joyX * st.joyX + (long)st.joyY * st.joyY;
  if (joy < 0 && lastJoy >= 0 && r2 > 300L * 300L) joy = lastJoy;
  int tilt = st.imuOk ? tiltDirection(st.tiltX, st.tiltY, TILT_G) : -1;
  if (tilt < 0 && lastTilt >= 0 && st.imuOk && tiltDirection(st.tiltX, st.tiltY, TILT_G - 0.1f) >= 0) tilt = lastTilt;
  int keys = st.buttons;
  if (joy == lastJoy && tilt == lastTilt && keys == lastKeys) return;
  lastJoy = joy;
  lastTilt = tilt;
  lastKeys = keys;
  Serial.printf("Now:  joystick %s   tilt %s   keys %s%s%s%s\n",
                joy >= 0 ? items[I_JOY + joy].label : "-",
                tilt >= 0 ? items[I_TILT_LEFT + tilt].label : "-",
                (keys & BTN_KEY1) ? "KEY1 " : "", (keys & BTN_KEY2) ? "KEY2 " : "",
                (keys & BTN_STICK) ? "PRESS " : "", keys ? "" : "-");
}

void readInputs() {
  if (st.buttons & BTN_KEY1) mark(I_KEY1);
  if (st.buttons & BTN_KEY2) mark(I_KEY2);
  if (st.buttons & BTN_STICK) mark(I_PRESS);
  int dir = stickDirection(st.joyX, st.joyY);
  if (dir >= 0) mark(I_JOY + dir);
  int tilt = tiltDirection(st.tiltX, st.tiltY, TILT_G);
  if (st.imuOk && tilt >= 0) mark(I_TILT_LEFT + tilt);
  printNow();
  presses |= st.buttons & ~prevButtons;
  prevButtons = st.buttons;

  if (st.pingEcho != lastEcho) {   // the controller answered a command
    lastEcho = st.pingEcho;
    uint16_t age = pingId - st.pingEcho;
    if (age < 32) {
      rttSum += millis() - pingSentAt[st.pingEcho % 32];
      rttCount++;
    }
  }
}

// A message arrived: handle connecting, reconnecting and restarts
void handleMessage() {
  uint8_t mac[6];
  portENTER_CRITICAL(&rxLock);
  st = rxState;
  memcpy(mac, rxMac, 6);
  rxNew = false;
  portEXIT_CRITICAL(&rxLock);

  if (!controllerKnown) {
    memcpy(controllerMac, mac, 6);
    addPeer(controllerMac);
    controllerKnown = true;
    Serial.printf("Controller found: %02X:%02X:%02X:%02X:%02X:%02X (its screen shows ID %02X%02X%02X).\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], mac[3], mac[4], mac[5]);
  }

  if (!connected) {
    connected = true;
    mark(I_CONNECT);
    if (waitingReconnect) {
      waitingReconnect = false;
      mark(I_RECONNECT);
      Serial.printf("Controller back after %.1f s.\n", (millis() - lostTime) / 1000.0f);
    }
    if (!st.imuOk) Serial.println("The controller says its MPU6050 doesn't answer: tilt can't be tested.");
    controllerBootId = st.bootId;
    prevButtons = st.buttons;
    lastEcho = st.pingEcho;
    checklistChanged = true;
  } else if (st.bootId != controllerBootId) {
    controllerBootId = st.bootId;
    if (expectRestart) {
      Serial.println("Controller restarted and is back.");
    } else {
      drops++;
      Serial.println("The controller restarted by itself (low battery?).");
    }
    expectRestart = false;
    mark(I_RECONNECT);
    checklistChanged = true;
  }
}

void checkLost(uint32_t now) {
  if (!connected || (int32_t)(now - rxTime) < LOST_MS) return;
  connected = false;
  waitingReconnect = true;
  lostTime = now;
  if (phase != FINISHED) phase = TESTING;
  screenText[0] = 0;
  if (expectRestart) {
    Serial.println("Controller restarting...");
    expectRestart = false;
  } else {
    drops++;
    checklistChanged = true;
    Serial.println("Controller lost: no messages for 1 s. Switch it on again if you switched it off.");
  }
}

void updateStats(uint32_t now) {
  static uint32_t windowStart = 0;
  if (now - windowStart < STATS_MS) return;
  uint32_t received, lost, others;
  int32_t rssiSum;
  portENTER_CRITICAL(&rxLock);
  received = winReceived;
  lost = winLost;
  rssiSum = winRssiSum;
  others = otherControllers;
  winReceived = winLost = otherControllers = 0;
  winRssiSum = 0;
  portEXIT_CRITICAL(&rxLock);
  if (received > 0) {
    statRate = received * 1000.0f / (now - windowStart);
    statLoss = 100.0f * lost / (received + lost);
    statRssi = rssiSum / (int32_t)received;
    statRtt = rttCount ? rttSum / rttCount : -1;
  }
  rttSum = rttCount = 0;
  windowStart = now;
  if (others) Serial.println("(Ignoring messages from another controller: this test follows the first one it found.)");
}

void startOver() {
  for (int i = 0; i < ITEM_COUNT; i++) result[i] = R_TODO;
  if (connected) result[I_CONNECT] = R_PASS;
  drops = 0;
  phase = TESTING;
  screenText[0] = 0;
  checklistChanged = true;
  Serial.println("\nBOOT held: starting the checklist over.");
}

void restartController() {
  if (!connected) {
    Serial.println("BOOT: no controller connected.");
    return;
  }
  Serial.println("BOOT: restarting the controller...");
  expectRestart = true;
  restartId++;
}

// BOOT: short press = restart the controller, hold = start over (read every 20 ms to ignore bounce)
void checkBootButton() {
  static uint32_t lastRead = 0, downSince = 0;
  static bool wasDown = false;
  if (millis() - lastRead < 20) return;
  lastRead = millis();
  bool down = digitalRead(BOOT_BUTTON) == LOW;
  if (down && !wasDown) downSince = millis();
  if (!down && wasDown) {
    if (millis() - downSince >= LONG_PRESS_MS) startOver();
    else restartController();
  }
  wasDown = down;
}

void startLedShow() {
  Serial.println("\nLED check: all 5 LEDs show red, green, blue, white, then light up one by one.");
  phase = LED_SHOW;
  phaseStart = millis();
}

void startVibration() {
  Serial.println("\nVibration check: the controller vibrates for 1 second.");
  vibrateId++;
  phase = VIBRATE_PLAY;
  phaseStart = millis();
}

void startScreenCheck() {
  screenCode = random(100, 1000);
  snprintf(screenText, sizeof(screenText), "TEST %d", screenCode);
  Serial.printf("\nScreen check: does the controller's screen show TEST %d?   KEY1 = yes   KEY2 = no\n", screenCode);
  phase = SCREEN_ASK;
}

// Start the next output check that hasn't been answered yet
void nextOutputCheck() {
  if (result[I_LEDS] == R_TODO) startLedShow();
  else if (result[I_VIBRATION] == R_TODO) startVibration();
  else if (result[I_SCREEN] == R_TODO) startScreenCheck();
  else phase = FINISHED;
}

void updateOutputCheck() {
  uint8_t p = presses;
  presses = 0;
  if (!connected) return;
  bool yes = p & BTN_KEY1, no = p & BTN_KEY2, again = p & BTN_STICK;

  switch (phase) {
    case TESTING:
      if (inputsDone()) nextOutputCheck();
      break;
    case LED_SHOW: {
      static const uint8_t colours[4][3] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255}};
      int step = (millis() - phaseStart) / LED_STEP_MS;
      if (step < 4) {
        setAllLeds(colours[step][0], colours[step][1], colours[step][2]);
      } else if (step < 4 + CONTROLLER_LED_COUNT) {
        setAllLeds(0, 0, 0);
        ledColours[step - 4][0] = ledColours[step - 4][1] = ledColours[step - 4][2] = 255;
      } else {
        setAllLeds(255, 255, 255);
        Serial.println("Did all 5 LEDs show every colour and light up one by one?   KEY1 = yes   KEY2 = no   stick press = again");
        phase = LED_ASK;
      }
      break;
    }
    case LED_ASK:
      if (again) startLedShow();
      else if (yes || no) {
        setResult(I_LEDS, yes);
        nextOutputCheck();
      }
      break;
    case VIBRATE_PLAY:
      if (millis() - phaseStart >= VIBRATE_MS + 200) {
        Serial.println("Did you feel it?   KEY1 = yes   KEY2 = no   stick press = again");
        phase = VIBRATE_ASK;
      }
      break;
    case VIBRATE_ASK:
      if (again) startVibration();
      else if (yes || no) {
        setResult(I_VIBRATION, yes);
        nextOutputCheck();
      }
      break;
    case SCREEN_ASK:
      if (yes || no) {
        setResult(I_SCREEN, yes);
        screenText[0] = 0;
        nextOutputCheck();
      }
      break;
    case FINISHED:
      break;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  randomSeed(esp_random());

  freeBeforeRadio = ESP.getFreeHeap();
  WiFi.mode(WIFI_STA);
  WiFi.setChannel(CONTROLLER_CHANNEL);
  while (!WiFi.STA.started()) delay(10);
  if (esp_now_init() != ESP_OK) Serial.println("FAIL: ESP-NOW could not start");
  esp_now_register_recv_cb(onReceive);

  Serial.println("\nWiFi controller unit test");
  Serial.println("Switch the controller on. Press both keys and the joystick, push the joystick in all 8 directions,");
  Serial.println("and tilt the controller left, right, away from you and towards you.");
  Serial.println("BOOT: short press = restart the controller, hold 2 s = start over.");
  printChecklist();
}

void loop() {
  uint32_t now = millis();
  checkBootButton();

  if (rxNew) {
    handleMessage();
    readInputs();
  }
  checkLost(now);
  updateStats(now);

  if (phase != LED_SHOW && phase != LED_ASK && phase != FINISHED) showProgressLeds();
  updateOutputCheck();

  static uint32_t lastCommand = 0;
  if (connected && now - lastCommand >= COMMAND_MS) {
    lastCommand = now;
    if (phase == FINISHED) {
      bool allPassed = passedCount() == ITEM_COUNT;
      setAllLeds(allPassed ? 0 : 255, allPassed ? 255 : 0, 0);
    }
    sendCommand();
  }

  if (checklistChanged) {
    checklistChanged = false;
    printChecklist();
    if (phase == FINISHED) printSummary();
  }
  delay(2);
}
