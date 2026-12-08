/*
  Unit test: DS3231 real-time clock (no WiFi, no panel needed).
  Wiring: VCC -> 3V3, GND -> GND, SDA -> 21, SCL -> 22. Coin cell (CR2032) in the module.
  Library: RTClib (by Adafruit). Serial Monitor at 115200.

  Steps:
  1. If "kept time" shows ✗, type your phone's time:   set 2026-12-08 14:30:00
  2. Wait 2 minutes for "rate" to pass.
  3. Unplug the USB for 30 s, plug it back in, open the Serial Monitor again.

  Pass criteria (after step 3):
  - Every line shows [✓], and the time matches your phone within a few seconds.
  - Rate within ±100 ppm (±8.6 s a day). This only catches a badly wrong clock: the ESP32's own
    crystal (±10-20 ppm) is less accurate than the DS3231 (±2 ppm).

  If it fails:
  - Not found -> wiring.
  - Kept time ✗ after step 3 -> the clock stopped while unplugged. The time it shows tells why:
      2000-01-01          -> the cell isn't reaching the chip (empty, missing, loose, wrong way round)
      when you unplugged  -> a weak cell: it kept the time but not the clock running
  - On battery ✗ -> the chip is set to stop its clock while on the cell (EOSC, bit 7 of control
    register 0x0E), so kept time fails even with a good cell. This test only reports the setting.
  - Rate ✗ -> a faulty module, or not a genuine DS3231.
*/

#include <RTClib.h>
#include "../../ESP32/parameters.h"

#define RTC_ADDRESS     0x68  // the DS3231's I2C address
#define RATE_SECONDS    120   // compare with the ESP32's crystal for this long
#define RATE_LIMIT_PPM  100

RTC_DS3231 rtc;
bool ticking = false;
int rateResult = 0;   // 0 = not yet, 1 = pass, -1 = fail
int lastSecond = -1;
uint32_t rateStartTime = 0, rateStartMs = 0, lastPollMs = 0, lastPrint = 0;
long rateSeconds = 0;
float ratePpm = 0;

const char *box(int result) { return result > 0 ? "[✓]" : result < 0 ? "[✗]" : "[ ]"; }

// Reads one register straight from the chip, without RTClib
uint8_t readRegister(uint8_t reg) {
  Wire.beginTransmission(RTC_ADDRESS);
  Wire.write(reg);
  Wire.endTransmission();
  Wire.requestFrom(RTC_ADDRESS, 1);
  return Wire.read();
}

void printStatus() {
  uint8_t status = readRegister(0x0F);   // bit 7: the chip's own "clock stopped" flag, cleared only by set
  bool kept = !(status & 0x80);
  Serial.printf("\n%s found\n", box(1));
  Serial.printf("%s kept time   %s (status register 0x%02X)\n", box(kept ? 1 : -1),
                kept ? "the clock hasn't stopped since it was set" : "the chip says its clock STOPPED", status);
  uint8_t control = readRegister(0x0E);  // bit 7 (EOSC): 1 = the chip stops its clock while on the cell
  bool runsOnCell = !(control & 0x80);
  Serial.printf("%s on battery  %s (control register 0x%02X)\n", box(runsOnCell ? 1 : -1),
                runsOnCell ? "set to keep running on the cell" : "set to STOP the clock on the cell", control);
  Serial.printf("%s ticking\n", box(ticking));
  Serial.printf("%s rate        ", box(rateResult));
  if (rateSeconds > 0) Serial.printf("%+.0f ppm (%+.1f s a day) after %ld s\n", ratePpm, ratePpm * 0.0864, rateSeconds);
  else Serial.println("measuring...");
  Serial.printf("    time        %s   <- compare with your phone (chip %.2f °C)\n",
                rtc.now().timestamp().c_str(), rtc.getTemperature());
  if (!kept) Serial.println("    To set the time, type:   set YYYY-MM-DD HH:MM:SS");
  lastPrint = millis();
}

// Ticking, and the clock's rate compared with the ESP32's millis()
void checkTicking() {
  uint32_t gap = millis() - lastPollMs;   // the second changed somewhere in this gap
  lastPollMs = millis();
  DateTime t = rtc.now();
  if (t.second() == lastSecond) return;
  uint32_t ms = millis() - gap / 2;       // the moment the second changed: read it before any printing
  bool first = lastSecond < 0;
  lastSecond = t.second();
  if (first) return;
  if (!ticking) { ticking = true; printStatus(); }
  if (gap > 5) return;                    // we were busy printing: this second isn't exact

  if (rateStartMs == 0) { rateStartTime = t.unixtime(); rateStartMs = ms; return; }
  rateSeconds = t.unixtime() - rateStartTime;
  ratePpm = (rateSeconds * 1000.0 - (ms - rateStartMs)) * 1e6 / (ms - rateStartMs);
  if (rateResult == 0 && rateSeconds >= RATE_SECONDS) {
    rateResult = fabs(ratePpm) <= RATE_LIMIT_PPM ? 1 : -1;
    printStatus();
  }
}

void checkSetCommand() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  int y, mo, d, h, mi, s;
  if (sscanf(line.c_str(), "set %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) {
    Serial.println("Type:  set YYYY-MM-DD HH:MM:SS");
    return;
  }
  rtc.adjust(DateTime(y, mo, d, h, mi, s));   // also clears the "clock stopped" flag
  rateStartMs = 0;                            // the time jumped: measure the rate again
  rateSeconds = 0;
  rateResult = 0;
  printStatus();
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  delay(3000);   // time for the Serial Monitor to reconnect after plugging in
  Wire.begin(RTC_SDA_PIN, RTC_SCL_PIN);
  while (!rtc.begin(&Wire)) {
    Serial.println("[✗] found   DS3231 not found: check SDA -> 21, SCL -> 22, VCC -> 3V3, GND.");
    delay(2000);
  }
  Serial.println("\nDS3231 clock unit test");
  printStatus();
}

void loop() {
  checkTicking();
  checkSetCommand();
  if (millis() - lastPrint >= 30000) printStatus();   // the time, every 30 s
  delay(2);
}
