/*
  Memory baseline: how much RAM our ESP32 board gives a sketch before anything is started.
  Nothing needs to be connected. Upload it once with each board package we use and copy the
  printed #define line into ESP32/memory_baseline.h:
    Tools > Board > esp32 > ESP32 Dev Module            -> BASELINE_ESP32_KB
    Tools > Board > esp32_bluepad32 > ESP32 Dev Module  -> BASELINE_BLUEPAD32_KB
  Also copy both values to the top of ds4_controller_test (it can't include that file).
  Measure again after updating a board package.
*/

uint32_t freeAtStart, largestBlock, totalHeap;

void printBaseline() {
#ifdef CONFIG_BLUEPAD32_MAX_DEVICES
  const char *package = "esp32_bluepad32 (Bluetooth already took its share)";
  const char *name = "BASELINE_BLUEPAD32_KB";
#else
  const char *package = "esp32 by Espressif Systems";
  const char *name = "BASELINE_ESP32_KB";
#endif
  Serial.printf("\nBoard package:        %s, Arduino core %d.%d.%d\n", package,
                ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR, ESP_ARDUINO_VERSION_PATCH);
  Serial.printf("RAM for programs:     %u KB  (the chip has 520 KB; the rest holds code that runs from RAM)\n",
                (unsigned)(totalHeap / 1024));
  Serial.printf("  used by the system: %u KB  (Arduino core, its tasks, Serial)\n",
                (unsigned)((totalHeap - freeAtStart) / 1024));
  Serial.printf("  free for your code: %u KB  <- the baseline\n", (unsigned)(freeAtStart / 1024));
  Serial.printf("Biggest free piece:   %u KB  (no single allocation can be bigger)\n",
                (unsigned)(largestBlock / 1024));
  Serial.printf("Copy into ESP32/memory_baseline.h:   #define %s  %u\n", name, (unsigned)(freeAtStart / 1024));
}

void setup() {
  Serial.begin(115200);
  freeAtStart = ESP.getFreeHeap();
  largestBlock = ESP.getMaxAllocHeap();
  totalHeap = ESP.getHeapSize();
}

void loop() {
  printBaseline();   // again every 5 s, so it's there whenever the Serial Monitor opens
  delay(5000);
}
