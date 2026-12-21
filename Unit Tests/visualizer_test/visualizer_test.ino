/*
  Visualizer test: the sound visualizer on its own, with only the panel and Bluetooth.
  A phone pairs with "Smart Matrix" and plays music; the panel shows it as 16 bars (bass on the left).

  It lives here, not in the firmware, because the firmware has no room for Bluetooth: Bluetooth needs about
  100 KB of RAM, and with WiFi, the web page and the panel there wasn't enough left (the board crashed).
  It stays here until the team decides how to get the music (Bluetooth, from the laptop over WiFi, ...).

  Needs the ESP32-A2DP library, version 1.8.12. It isn't in the Library Manager: download
  https://github.com/pschatzmann/ESP32-A2DP/archive/refs/tags/v1.8.12.zip (don't unzip it) and add it with
  Sketch > Include Library > Add .ZIP Library. The warning "AudioTools library is not included first or installed"
  is expected: the code sends the sound to the amp itself.
  Board: ESP32 Dev Module (not the Bluepad32 board), default partition scheme.

  How to test:
    1. Upload and open the Serial Monitor (115200).
    2. The panel shows "PAIR WITH Smart Matrix Bluetooth". Pair your phone with "Smart Matrix" and play music.
    3. The bars move with the music. BOOT switches the style (Spectrum bars, Mirror wave).
  No speaker amp is wired yet, so you won't hear the music: the phone sends it to the board.
  If it crashes twice in a row, it stops and shows CRASHED and the reason on the panel. BOOT tries again.
*/
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include "../../ESP32/parameters.h"
#include "BluetoothAudio.h"
#include "VisualizerFeature.h"

// ---- Bluetooth speaker
// ASSUMED, not wired or tested yet: a MAX98357A I2S amp (from the course template) with a 4-8 ohm speaker,
// powered from the same 5 V charger. The template's pins (26, 25, 22) are taken by the panel and the RTC,
// so it uses the last 3 free output pins. GPIO 2 is a boot pin: the amp only listens on DIN, so uploads
// should still work. If they fail with the amp connected, move DIN to another pin.
#define AMP_BCLK_PIN  32
#define AMP_LRC_PIN   33      // also called WS or LRCLK
#define AMP_DIN_PIN   2
#define BT_NAME       "Smart Matrix"   // the name phones see when they pair

MatrixPanel_I2S_DMA *panel;
VisualizerFeature visualizer;
int style = 0;

void printMemory(const char *when) {
  Serial.printf("Memory (%s): %u KB free, biggest block %u KB, lowest so far %u KB\n", when,
                (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMaxAllocHeap() / 1024),
                (unsigned)(ESP.getMinFreeHeap() / 1024));
}

// ---- stop instead of restarting forever: kept through a restart, not through a power cut
RTC_NOINIT_ATTR uint32_t crashMagic, crashesInARow, memoryFails;
const uint32_t CRASH_MAGIC = 0x43524153;

void onMemoryFailed(size_t, uint32_t, const char *) {
  memoryFails++;
}

void printCentered(const char *text, int y, uint16_t color) {
  panel->setTextColor(color);
  panel->setCursor((panel->width() - 6 * (int)strlen(text)) / 2, y);
  panel->print(text);
}

// A crash again right after a restart: show why and wait for BOOT
void stopIfCrashing() {
  esp_reset_reason_t why = esp_reset_reason();
  bool power = why == ESP_RST_BROWNOUT;
  bool crashed = power || why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT;
  if (crashMagic != CRASH_MAGIC || !crashed) crashesInARow = memoryFails = 0;
  else crashesInARow++;
  crashMagic = CRASH_MAGIC;
  bool noMemory = memoryFails > 0;
  memoryFails = 0;
  heap_caps_register_failed_alloc_callback(onMemoryFailed);
  if (crashesInARow < 2) return;

  const char *reason = power ? "POWER DIP" : noMemory ? "NO MEMORY" : "ERROR";
  Serial.printf("Crashed again right after a restart (%s). Stopped: press BOOT to try again.\n", reason);
  panel->fillScreen(0);
  panel->setTextSize(1);
  printCentered("CRASHED", 12, panel->color565(255, 40, 40));
  printCentered(reason, 26, panel->color565(255, 200, 0));
  printCentered("BOOT:", 42, panel->color565(90, 90, 110));
  printCentered("TRY AGAIN", 52, panel->color565(90, 90, 110));
  while (digitalRead(BOOT_BUTTON) == HIGH) delay(20);
  crashesInARow = 0;
  ESP.restart();
}

void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);

  HUB75_I2S_CFG::i2s_pins pins = PANEL_PINS;
  HUB75_I2S_CFG cfg(PANEL_WIDTH, PANEL_HEIGHT, PANEL_CHAIN, pins);
  cfg.clkphase = PANEL_CLKPHASE;
  panel = new MatrixPanel_I2S_DMA(cfg);
  if (!panel->begin()) {
    Serial.println("The panel didn't start (not enough memory?)");
    while (true) delay(1000);
  }
  panel->setBrightness8(BRIGHTNESS);
  stopIfCrashing();

  printMemory("before Bluetooth");
  Serial.flush();
  if (!BluetoothAudio::begin(BT_NAME, AMP_BCLK_PIN, AMP_LRC_PIN, AMP_DIN_PIN))
    Serial.println("Speaker: output didn't start (the bars still work)");
  printMemory("after Bluetooth started");
  Serial.printf("Pair your phone with \"%s\" and play music. BOOT: next style.\n", BT_NAME);

  visualizer.setStyle(style);
  visualizer.begin(panel);
}

void loop() {
  visualizer.update();

  // BOOT: the next style
  static bool wasDown = false;
  static uint32_t lastChange = 0;
  bool down = digitalRead(BOOT_BUTTON) == LOW;
  if (down != wasDown && millis() - lastChange >= 50) {
    wasDown = down;
    lastChange = millis();
    if (down) {
      style = (style + 1) % VIS_STYLE_COUNT;
      visualizer.setStyle(style);
      Serial.printf("Style: %s\n", VIS_STYLE_LABELS[style]);
    }
  }

  // Memory: when a phone connects or leaves, and every 10 seconds
  static uint32_t lastMemory = 0;
  static bool wasConnected = false;
  bool connected = BluetoothAudio::connected();
  if (connected != wasConnected || millis() - lastMemory >= 10000) {
    printMemory(connected != wasConnected ? (connected ? "a phone connected" : "the phone left") : "every 10 s");
    wasConnected = connected;
    lastMemory = millis();
  }
  if (crashesInARow && millis() > 60000) crashesInARow = 0;   // ran a minute: the next crash is a new one
}
