// Messages between the WiFi controller (CS-NETA-WiFi board, ESP32-C3) and the display ESP32.
// They are sent with ESP-NOW: WiFi radio, straight from one ESP to the other, no router needed.
// Used by Controller/controller_firmware and Unit Tests/wifi_controller_test.
#pragma once
#include <stdint.h>

#define CONTROLLER_CHANNEL    1            // WiFi channel both sides use (1, 6 or 11)
#define CONTROLLER_MAGIC      0x4154454E   // marks our messages ("NETA")
#define CONTROLLER_LED_COUNT  5

// Buttons in ControllerState.buttons
#define BTN_KEY1   0x01   // yellow
#define BTN_KEY2   0x02   // red
#define BTN_STICK  0x04   // joystick pressed down

// Controller -> display, 50 times a second
struct ControllerState {
  uint32_t magic;
  uint32_t bootId;      // random number picked at power-on: a new value means the controller restarted
  uint16_t seq;         // +1 for every message, to count lost messages
  uint16_t pingEcho;    // the last pingId the controller received, to measure the round-trip time
  int16_t joyX, joyY;   // -512 .. 512, 0 = centre (left and up are negative)
  uint8_t buttons;      // BTN_KEY1 | BTN_KEY2 | BTN_STICK
  uint8_t imuOk;        // 1 if the MPU6050 answered
  int16_t tiltX;        // + = tilted right (right edge down), 16384 = 1 g
  int16_t tiltY;        // + = tilted away from you (top edge down), 16384 = 1 g
} __attribute__((packed));

// Display -> controller, 10 times a second
struct ControllerCommand {
  uint32_t magic;
  uint16_t pingId;
  uint8_t leds[CONTROLLER_LED_COUNT][3];   // red, green, blue of each LED
  uint8_t vibrateId;                       // change it to start a vibration of vibrateMs
  uint16_t vibrateMs;
  uint8_t restartId;                       // change it to restart the controller
  char text[16];                           // shown on the screen; empty = show the live values
} __attribute__((packed));
