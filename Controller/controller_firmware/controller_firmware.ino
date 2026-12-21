/*
  Firmware for the WiFi controller: CS-NETA-WiFi board with an ESP32-C3 and a 0.42" screen.
  Sends the joystick, KEY1, KEY2 and the MPU6050 tilt to the display ESP32 with ESP-NOW,
  50 times a second, and follows the display's commands: LED colours, vibration, screen text.

  Board:     Tools > Board > esp32 > "ESP32C3 Dev Module" (esp32 by Espressif Systems 3.3.12).
             Tools > USB CDC On Boot > Enabled, to see its messages in the Serial Monitor.
  Libraries: U8g2 (by oliver), Adafruit NeoPixel.
  Upload:    if it doesn't connect, hold BOO on the small purple board, press RST, release BOO.
  Don't touch the joystick while the controller starts: that position becomes the centre.
  Don't hold the red key (KEY2) while switching on: it is wired to the chip's boot pin.
  The workshop's original code is on GitHub (seesys-academy/CS-NETA-WIFI) if you want it back.
  Pins: from its Test_07_WebDashboard example (the code this board came with). Its README and Pins.h
  list older pins (KEY2 on IO8, LEDs on IO1), which don't match this board.

  Screen: live values, LINK OK once the display answers, the WiFi channel, the controller's ID and
  the LED brightness it was uploaded with (L10 = LED_BRIGHTNESS 10).
  LEDs: the first one blinks blue while no display answers.
  Channel: until a display answers, the controller tries WiFi channels 1 to 13 in turn, so it finds the
  display on whatever channel the display's WiFi network uses. After losing the display (it restarted or was
  unplugged), every other try is the channel it was last on, so it reconnects within about half a second.
*/

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <Adafruit_NeoPixel.h>
#include "../../ESP32/controller_protocol.h"

// Pins of the CS-NETA-WiFi board
#define JOY_X_PIN   4
#define JOY_Y_PIN   3
#define JOY_SW_PIN  7    // joystick press, LOW = pressed
#define KEY1_PIN    0    // yellow, LOW = pressed
#define KEY2_PIN    9    // red, LOW = pressed (also the chip's boot pin)
#define MOTOR_PIN   10   // HIGH = vibrate
#define LED_PIN     2    // WS2812B data
#define SDA_PIN     5    // screen and MPU6050
#define SCL_PIN     6
#define MPU_ADDR    0x68

#define INVERT_X         false   // true if left and right come out swapped
#define INVERT_Y         true    // true if up and down come out swapped (this joystick reads high when pushed up)
#define TILT_SWAP_XY     false   // true if tilting left / right shows up as ↑ / ↓
#define INVERT_TILT_X    false   // true if tilting left and right come out swapped
#define INVERT_TILT_Y    false   // true if tilting away and towards you come out swapped
#define LED_BRIGHTNESS   1      // 0-255
#define SEND_MS          20      // 50 messages a second
#define LINK_TIMEOUT_MS  1000    // no command for this long = no display
#define SEARCH_MS        250     // while no display answers: try the next WiFi channel this often

U8G2_SSD1306_72X40_ER_F_HW_I2C screen(U8G2_R0, U8X8_PIN_NONE, SCL_PIN, SDA_PIN);
Adafruit_NeoPixel leds(CONTROLLER_LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t myMac[6];
uint8_t displayMac[6];
bool displayKnown = false;
int channel = CONTROLLER_CHANNEL;   // the WiFi channel the radio is on
int lastGoodChannel = 0;            // where the display answered last (0 = not found yet)
int nextChannel = CONTROLLER_CHANNEL;   // the next one to try in the round of 1 to 13

// Latest command, written by the WiFi task
portMUX_TYPE cmdLock = portMUX_INITIALIZER_UNLOCKED;
ControllerCommand received;
uint8_t receivedMac[6];
volatile bool cmdNew = false;
volatile uint32_t cmdTime = 0;

ControllerCommand current = {};   // the command being followed
bool haveCmd = false;
int lastVibrateId = -1, lastRestartId = -1;   // -1 = learn the value from the next command
uint32_t vibrateUntil = 0;

ControllerState state = {};
int centerX = 2048, centerY = 2048;

void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(ControllerCommand)) return;
  ControllerCommand c;
  memcpy(&c, data, sizeof(c));
  if (c.magic != CONTROLLER_MAGIC) return;
  portENTER_CRITICAL(&cmdLock);
  received = c;
  memcpy(receivedMac, info->src_addr, 6);
  cmdNew = true;
  cmdTime = millis();
  portEXIT_CRITICAL(&cmdLock);
}

bool addPeer(const uint8_t *mac) {
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = 0;   // the channel the radio is on (it changes while searching)
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  return esp_now_add_peer(&peer) == ESP_OK;
}

bool imuStart() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);   // power management register: wake up
  Wire.write(0);
  return Wire.endTransmission() == 0;
}

bool imuRead() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);   // first acceleration register
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint16_t)MPU_ADDR, (uint8_t)6) != 6) return false;
  uint8_t b[6];
  for (int i = 0; i < 6; i++) b[i] = Wire.read();
  int16_t ax = (int16_t)((b[0] << 8) | b[1]);
  int16_t ay = (int16_t)((b[2] << 8) | b[3]);
  if (TILT_SWAP_XY) {
    int16_t t = ax;
    ax = ay;
    ay = t;
  }
  // Tilting an edge down makes the sensor's reading along that edge negative
  state.tiltX = INVERT_TILT_X ? ax : -ax;
  state.tiltY = INVERT_TILT_Y ? ay : -ay;
  return true;
}

// Raw 0-4095 -> -512..512 around the centre measured at start-up
int scaleAxis(int raw, int center, bool invert) {
  long v = raw - center;
  v = v > 0 ? v * 512 / max(1, 4095 - center) : v * 512 / max(1, center);
  v = constrain(v, -512L, 512L);
  return invert ? -v : v;
}

void readInputs() {
  state.joyX = scaleAxis(analogRead(JOY_X_PIN), centerX, INVERT_X);
  state.joyY = scaleAxis(analogRead(JOY_Y_PIN), centerY, INVERT_Y);
  state.buttons = 0;
  if (digitalRead(KEY1_PIN) == LOW) state.buttons |= BTN_KEY1;
  if (digitalRead(KEY2_PIN) == LOW) state.buttons |= BTN_KEY2;
  if (digitalRead(JOY_SW_PIN) == LOW) state.buttons |= BTN_STICK;
  state.imuOk = imuRead();
}

void sendState(bool linked) {
  state.seq++;
  state.pingEcho = current.pingId;
  esp_now_send(linked && displayKnown ? displayMac : BROADCAST, (uint8_t *)&state, sizeof(state));
}

// Follow a new command from the display
void handleCommand() {
  uint8_t mac[6];
  portENTER_CRITICAL(&cmdLock);
  current = received;
  memcpy(mac, receivedMac, 6);
  cmdNew = false;
  portEXIT_CRITICAL(&cmdLock);
  current.text[sizeof(current.text) - 1] = 0;
  haveCmd = true;

  if (!displayKnown || memcmp(mac, displayMac, 6) != 0) {
    if (displayKnown) esp_now_del_peer(displayMac);
    memcpy(displayMac, mac, 6);
    displayKnown = addPeer(displayMac);
    Serial.printf("Display found: %02X:%02X:%02X:%02X:%02X:%02X on channel %d\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], channel);
  }

  if (lastVibrateId >= 0 && current.vibrateId != lastVibrateId) {
    vibrateUntil = millis() + current.vibrateMs;
    digitalWrite(MOTOR_PIN, HIGH);
  }
  lastVibrateId = current.vibrateId;

  if (lastRestartId >= 0 && current.restartId != lastRestartId) {
    Serial.println("Restart requested by the display.");
    leds.clear();
    leds.show();
    delay(50);
    ESP.restart();
  }
  lastRestartId = current.restartId;

  sendState(true);   // answer right away, so the display can measure the round trip
}

void showLeds(bool linked, uint32_t now) {
  static uint8_t shown[CONTROLLER_LED_COUNT][3];
  static bool first = true;
  uint8_t want[CONTROLLER_LED_COUNT][3] = {};
  if (linked) memcpy(want, current.leds, sizeof(want));
  else if ((now / 500) % 2) want[0][2] = 255;   // searching: first LED blinks blue
  if (!first && memcmp(want, shown, sizeof(want)) == 0) return;
  first = false;
  memcpy(shown, want, sizeof(want));
  for (int i = 0; i < CONTROLLER_LED_COUNT; i++) leds.setPixelColor(i, want[i][0], want[i][1], want[i][2]);
  leds.show();
}

void drawScreen(bool linked) {
  char line[20];
  screen.clearBuffer();
  if (linked && current.text[0]) {
    screen.setFont(u8g2_font_7x14B_tr);
    screen.drawStr((72 - screen.getStrWidth(current.text)) / 2, 26, current.text);
  } else {
    screen.setFont(u8g2_font_5x8_tr);
    snprintf(line, sizeof(line), "X%4d Y%4d", state.joyX, state.joyY);
    screen.drawStr(0, 7, line);
    snprintf(line, sizeof(line), "K1 %d K2 %d S %d", (state.buttons & BTN_KEY1) ? 1 : 0,
             (state.buttons & BTN_KEY2) ? 1 : 0, (state.buttons & BTN_STICK) ? 1 : 0);
    screen.drawStr(0, 15, line);
    if (state.imuOk) snprintf(line, sizeof(line), "T %+.1f %+.1f", state.tiltX / 16384.0f, state.tiltY / 16384.0f);
    else snprintf(line, sizeof(line), "NO MPU6050");
    screen.drawStr(0, 23, line);
    snprintf(line, sizeof(line), linked ? "LINK OK CH%d" : "SEARCHING CH%d", channel);
    screen.drawStr(0, 31, line);
    snprintf(line, sizeof(line), "ID %02X%02X%02X L%d", myMac[3], myMac[4], myMac[5], LED_BRIGHTNESS);
    screen.drawStr(0, 39, line);
  }
  screen.sendBuffer();
}

void setup() {
  Serial.begin(115200);
  pinMode(KEY1_PIN, INPUT);     // the board has its own pull-up resistors
  pinMode(KEY2_PIN, INPUT);
  pinMode(JOY_SW_PIN, INPUT);
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  leds.begin();
  leds.setBrightness(LED_BRIGHTNESS);
  leds.clear();
  leds.show();

  Wire.begin(SDA_PIN, SCL_PIN);
  screen.begin();
  state.imuOk = imuStart();

  long sumX = 0, sumY = 0;   // joystick centre
  for (int i = 0; i < 32; i++) {
    sumX += analogRead(JOY_X_PIN);
    sumY += analogRead(JOY_Y_PIN);
    delay(2);
  }
  centerX = sumX / 32;
  centerY = sumY / 32;

  WiFi.mode(WIFI_STA);
  WiFi.setChannel(CONTROLLER_CHANNEL);
  while (!WiFi.STA.started()) delay(10);
  esp_wifi_get_mac(WIFI_IF_STA, myMac);
  if (esp_now_init() != ESP_OK) Serial.println("ESP-NOW failed to start");
  esp_now_register_recv_cb(onReceive);
  addPeer(BROADCAST);

  state.magic = CONTROLLER_MAGIC;
  state.bootId = esp_random();
  Serial.printf("Controller %02X:%02X:%02X:%02X:%02X:%02X, searching from channel %d, joystick centre %d / %d, MPU6050 %s\n",
                myMac[0], myMac[1], myMac[2], myMac[3], myMac[4], myMac[5], CONTROLLER_CHANNEL,
                centerX, centerY, state.imuOk ? "found" : "NOT found");
}

void loop() {
  uint32_t now = millis();
  if (cmdNew) handleCommand();

  bool linked = haveCmd && (int32_t)(now - cmdTime) < LINK_TIMEOUT_MS;
  if (!linked) lastVibrateId = lastRestartId = -1;   // learn the values again from the next display

  if (linked) lastGoodChannel = channel;
  static uint32_t lastHop = 0;
  if (!linked && now - lastHop >= SEARCH_MS) {   // no display: try another channel
    lastHop = now;
    // Every other try is the channel the display was last on: after a restart it comes back there (its router's)
    if (lastGoodChannel && channel != lastGoodChannel) {
      channel = lastGoodChannel;
    } else {
      nextChannel = nextChannel % 13 + 1;
      if (nextChannel == lastGoodChannel) nextChannel = nextChannel % 13 + 1;   // tried every other time anyway
      channel = nextChannel;
    }
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  }

  static uint32_t lastSend = 0;
  if (now - lastSend >= SEND_MS) {
    lastSend = now;
    readInputs();
    sendState(linked);
  }

  if (vibrateUntil && (int32_t)(now - vibrateUntil) >= 0) {
    digitalWrite(MOTOR_PIN, LOW);
    vibrateUntil = 0;
  }

  showLeds(linked, now);

  static uint32_t lastDraw = 0;
  if (now - lastDraw >= 100) {
    lastDraw = now;
    drawScreen(linked);
  }
  delay(1);
}
