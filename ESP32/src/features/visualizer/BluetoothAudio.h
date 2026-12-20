// Bluetooth speaker: phones and laptops pair with BT_NAME and play music to it.
// The music goes out to the speaker (an I2S amp on I2S0: the panel library uses I2S1), and on the way it's
// measured: overall loudness and VIS_BANDS bands from bass to treble, for the visualizer.
// The measuring runs in the Bluetooth task, so loop() only reads the latest numbers (a lock keeps them apart).
//
// Needs the ESP32-A2DP library by Phil Schatzmann (installed from its ZIP, see the README).
// Its warning "AudioTools library is not included first or installed" is expected: we send the sound
// to the amp ourselves, so AudioTools isn't needed.
#pragma once
#include <Arduino.h>

namespace BluetoothAudio {
  bool begin(const char *name, int bclkPin, int lrcPin, int dinPin);   // false if the speaker output didn't start
  bool connected();            // a phone or laptop is paired and connected
  bool playing();              // it's sending audio right now
  void bands(float *out);      // VIS_BANDS values, 0 (silent) to 1 (loudest lately)
  uint32_t soundForMs();       // how long the sound has been going without a pause, 0 if silent
  uint32_t quietForMs();       // how long since the last sound (a big number if there never was any)
}
