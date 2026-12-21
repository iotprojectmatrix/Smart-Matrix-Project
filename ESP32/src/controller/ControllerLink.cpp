#include <WiFi.h>
#include <esp_now.h>
#include "ControllerLink.h"

#define LINK_TIMEOUT_MS  1000   // no message for this long = no controller
#define COMMAND_MS       100    // 10 commands a second keep the controller linked

// The latest message, written by the WiFi task
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static ControllerState received = {};
static uint8_t receivedMac[6];
static uint32_t receivedAt = 0;
static bool heard = false;

static uint8_t controllerMac[6];
static bool havePeer = false;
static bool connected = false;
static ControllerCommand command = {};
static uint32_t lastCommand = 0;
static bool changed = false;   // LEDs or text changed: send them now

static void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(ControllerState)) return;
  ControllerState state;
  memcpy(&state, data, sizeof(state));
  if (state.magic != CONTROLLER_MAGIC) return;
  portENTER_CRITICAL(&lock);
  received = state;
  memcpy(receivedMac, info->src_addr, 6);
  receivedAt = millis();
  heard = true;
  portEXIT_CRITICAL(&lock);
}

static void sendCommand() {
  lastCommand = millis();
  changed = false;
  command.pingId++;
  esp_now_send(controllerMac, (uint8_t *)&command, sizeof(command));
}

void controllerBegin() {
  if (WiFi.getMode() == WIFI_OFF) {   // no WiFi in SECRETS.h: start the radio just for the controller
    WiFi.mode(WIFI_STA);
    WiFi.setChannel(CONTROLLER_CHANNEL);
  }
  for (int i = 0; i < 100 && !WiFi.STA.started(); i++) delay(10);   // ESP-NOW needs the radio running
  if (esp_now_init() != ESP_OK) {
    Serial.println("Controller: ESP-NOW didn't start");
    return;
  }
  esp_now_register_recv_cb(onReceive);
  command.magic = CONTROLLER_MAGIC;
}

void controllerUpdate() {
  uint8_t mac[6];
  uint32_t at;
  bool fresh;
  portENTER_CRITICAL(&lock);
  memcpy(mac, receivedMac, 6);
  at = receivedAt;
  fresh = heard;
  heard = false;
  portEXIT_CRITICAL(&lock);

  if (fresh && (!havePeer || memcmp(mac, controllerMac, 6) != 0)) {   // a controller we don't know yet
    if (havePeer) esp_now_del_peer(controllerMac);
    memcpy(controllerMac, mac, 6);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, mac, 6);
    peer.channel = 0;   // the channel WiFi is on
    peer.ifidx = WIFI_IF_STA;
    havePeer = esp_now_add_peer(&peer) == ESP_OK;
    if (havePeer) sendCommand();   // answer right away, so it stops searching on this channel
  }

  bool now = havePeer && millis() - at < LINK_TIMEOUT_MS;
  if (now != connected) {
    connected = now;
    Serial.printf("Controller: %s\n", connected ? "connected" : "disconnected");
  }
  if (havePeer && (changed || millis() - lastCommand >= COMMAND_MS)) sendCommand();
}

bool controllerConnected() {
  return connected;
}

ControllerState controllerState() {
  ControllerState state = {};
  if (!connected) return state;
  portENTER_CRITICAL(&lock);
  state = received;
  portEXIT_CRITICAL(&lock);
  return state;
}

void controllerSetText(const char *text) {
  strncpy(command.text, text, sizeof(command.text) - 1);
  command.text[sizeof(command.text) - 1] = '\0';
  changed = true;
}

void controllerSetLeds(const uint8_t leds[CONTROLLER_LED_COUNT][3]) {
  memcpy(command.leds, leds, sizeof(command.leds));
  changed = true;
}

void controllerVibrate(uint16_t ms) {
  command.vibrateId++;
  command.vibrateMs = ms;
  if (havePeer) sendCommand();
}
