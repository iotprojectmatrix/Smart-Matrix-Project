// The WiFi game controller (Controller/controller_firmware) over ESP-NOW, see controller_protocol.h.
// The controller searches the WiFi channels until this board answers, so it works on whatever
// channel the WiFi network uses.
#pragma once
#include "../../controller_protocol.h"

void controllerBegin();                 // in setup(), after WiFi is set up
void controllerUpdate();                // in loop()
bool controllerConnected();
ControllerState controllerState();      // the latest one, all zeros when no controller is connected
void controllerSetText(const char *text);                             // on its screen; "" = its live values
void controllerSetLeds(const uint8_t leds[CONTROLLER_LED_COUNT][3]);  // red, green, blue of each LED
void controllerVibrate(uint16_t ms);
