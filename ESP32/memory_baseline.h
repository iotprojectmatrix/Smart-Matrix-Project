// Free memory (RAM) our ESP32 board gives a sketch before anything is started, in KB.
// Measured with Unit Tests/memory_baseline, once per board package. Measure again after updating one.
// The unit tests use these to show how much of the board an item takes. 0 = not measured yet.
#pragma once

#define BASELINE_ESP32_KB  323   // esp32 by Espressif Systems 3.3.12
#define BASELINE_BLUEPAD32_KB  165   // esp32_bluepad32 4.1.0 (Bluetooth is already running in this one)
