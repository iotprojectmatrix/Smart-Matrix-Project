/*
  Unit test: DS3231 real-time clock module, without WiFi (the LED matrix is not needed).
  Wiring: VCC -> 3.3V, GND -> GND, SDA -> GPIO 21, SCL -> GPIO 22. Coin cell battery in the module.
  Library: RTClib (by Adafruit).

  Prints a checklist in the Serial Monitor (115200) after every change and once a minute, with the
  clock's time: compare it with your computer's clock.
  - A clock with no valid time is set to the time this sketch was compiled (a little behind).
    To set it exactly, type in the Serial Monitor:   set 2026-12-06 14:30:00
  - Rate: the clock is compared with the ESP32's own crystal for 2 minutes.
  - Power off: press BOOT, unplug the ESP32 for at least 30 s, plug it back in. The result shows
    on the "kept time" line about 10 s later.

  Pass criteria:
  - Every item shows [✓], and the time matches your computer's clock within a few seconds.
  - Rate within ±100 ppm (±8.6 s a day). This only catches a badly wrong clock: the ESP32's crystal
    (±10-20 ppm) is less accurate than the DS3231 itself (±2 ppm).
  - "off for about N s" matches how long it was really unplugged.

  If it fails:
  - Not found -> wiring (SDA 21, SCL 22, VCC, GND).
  - Kept time [✗] showing 2000-01-01 (the clock's reset time) -> the coin cell isn't reaching
    the chip: empty, missing, loose or the wrong way round.
  - Kept time [✗] showing the moment you unplugged -> the cell kept the time but not
    the clock running: a weak cell.
  - Rate [✗] -> a faulty module, or not a genuine DS3231.
*/

#include <RTClib.h>
#include <Preferences.h>
#include "../../ESP32/parameters.h"

#define RATE_MIN_S      120   // compare the rate for at least this long
#define RATE_LIMIT_PPM  100
#define RTC_ADDRESS     0x68  // the DS3231's I2C address
#define SETTLE_MS       10000 // the Serial Monitor restarts the ESP32 when it reconnects: change
                              // nothing (clock, saved steps) before that has happened

enum Item { I_FOUND, I_VALID, I_TICK, I_RATE, I_POWER, ITEM_COUNT };
const char *labels[ITEM_COUNT] = {"found", "time valid", "ticking", "rate", "kept time"};
enum Result { R_TODO, R_PASS, R_FAIL };
uint8_t result[ITEM_COUNT];
bool checklistChanged = true;

RTC_DS3231 rtc;
Preferences prefs;      // keeps the power-off step through the power cut
bool found = false;
bool settled = false;
bool lostAtStart = false;
uint32_t armedAt = 0;   // BOOT was pressed before the power cut
String powerNote;       // the power-off result, shown on the "kept time" line

// Rate: the clock's seconds against the ESP32's millis()
int lastSecond = -1;
uint32_t rateStartTime = 0, rateStartMs = 0;
long rateSeconds = 0;
float ratePpm = 0;

void setResult(int item, bool ok) {
  result[item] = ok ? R_PASS : R_FAIL;
  checklistChanged = true;
}

void printChecklist() {
  int passed = 0;
  for (int i = 0; i < ITEM_COUNT; i++) if (result[i] == R_PASS) passed++;
  Serial.printf("\n===== CHECKLIST %d/%d =====\n", passed, ITEM_COUNT);
  for (int i = 0; i < ITEM_COUNT; i++) {
    Serial.printf("[%s] %-11s", result[i] == R_PASS ? "✓" : result[i] == R_FAIL ? "✗" : " ", labels[i]);
    if (i == I_VALID && found)
      Serial.printf(" %s   (chip temperature %.2f °C)", rtc.now().timestamp().c_str(), rtc.getTemperature());
    if (i == I_RATE) {
      if (rateSeconds > 0) Serial.printf(" %+.0f ppm (%+.1f s a day) after %ld s", ratePpm, ratePpm * 0.0864f, rateSeconds);
      else Serial.print(" measuring...");
    }
    if (i == I_POWER) {
      if (powerNote.length()) Serial.print(" " + powerNote);
      else if (result[I_POWER] == R_TODO) Serial.print(" press BOOT, unplug for 30 s, plug back in");
    }
    Serial.println();
  }
  Serial.println("=========================");
  if (passed == ITEM_COUNT) Serial.println("TEST COMPLETE: all passed.");
}

uint8_t readControl() {
  Wire.beginTransmission(RTC_ADDRESS);
  Wire.write(0x0E);   // control register
  Wire.endTransmission();
  Wire.requestFrom(RTC_ADDRESS, 1);
  return Wire.read();
}

void writeControl(uint8_t value) {
  Wire.beginTransmission(RTC_ADDRESS);
  Wire.write(0x0E);
  Wire.write(value);
  Wire.endTransmission();
}

// Runs at every start: reads the clock and reports, without changing anything
void startClock() {
  found = true;
  setResult(I_FOUND, true);
  lostAtStart = rtc.lostPower();   // the clock's "oscillator stopped" flag
  DateTime shown = rtc.now();
  uint32_t now = shown.unixtime();

  armedAt = prefs.getUInt("armed", 0);
  if (!armedAt) return;
  if (lostAtStart) {
    setResult(I_POWER, false);
    powerNote = "clock STOPPED, it showed " + shown.timestamp();
    if (shown.year() < 2001) powerNote += " (its reset time)";
    else powerNote += ", " + String(now - armedAt) + " s after BOOT";
  } else if (now - armedAt < 10) {
    powerNote = "too short: press BOOT again and unplug for at least 30 s";
    checklistChanged = true;
  } else {
    setResult(I_POWER, true);
    powerNote = "off for about " + String(now - armedAt) + " s";
  }
}

void setClock(const DateTime &t) {
  rtc.adjust(t);
  rateStartMs = 0;   // the time jumped: measure the rate again
  rateSeconds = 0;
}

// Runs once, SETTLE_MS after the start
void finishStart() {
  settled = true;
  if (armedAt) {
    prefs.remove("armed");
    prefs.putUChar("pwr", result[I_POWER]);
    prefs.putString("note", powerNote);
  }

  // EOSC bit: when set, the clock stops while on its battery. The chip keeps it through power
  // cuts, so code from a previous user can leave it on.
  uint8_t control = readControl();
  if (control & 0x80) {
    writeControl(control & ~0x80);
    Serial.println("The clock was set to stop while on its battery (EOSC bit). Turned that off.");
  }

  if (lostAtStart || rtc.now().year() < 2025) {
    Serial.println("The clock had no valid time: set it to when this sketch was compiled.");
    Serial.println("To set it exactly, type:   set YYYY-MM-DD HH:MM:SS");
    setClock(DateTime(F(__DATE__), F(__TIME__)));
  }
  setResult(I_VALID, !rtc.lostPower() && rtc.now().isValid());
}

void checkTicking() {
  static uint32_t lastPollMs = 0;
  uint32_t gap = millis() - lastPollMs;   // the second changed somewhere in this gap
  lastPollMs = millis();
  DateTime t = rtc.now();
  if (t.second() == lastSecond) return;
  uint32_t ms = millis() - gap / 2;       // the moment the clock's second changed (±gap/2)
  bool first = lastSecond < 0;
  lastSecond = t.second();
  if (first) return;
  if (result[I_TICK] == R_TODO) setResult(I_TICK, true);
  if (gap > 5) return;   // busy printing the checklist: this second's timing isn't exact

  if (rateStartMs == 0) {
    rateStartTime = t.unixtime();
    rateStartMs = ms;
    return;
  }
  rateSeconds = t.unixtime() - rateStartTime;
  ratePpm = (rateSeconds * 1000.0 - (ms - rateStartMs)) * 1e6 / (ms - rateStartMs);
  if (rateSeconds >= RATE_MIN_S && result[I_RATE] == R_TODO) setResult(I_RATE, fabs(ratePpm) <= RATE_LIMIT_PPM);
}

void checkSerialCommand() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  int y, mo, d, h, mi, s;
  if (sscanf(line.c_str(), "set %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) == 6) {
    setClock(DateTime(y, mo, d, h, mi, s));
    setResult(I_VALID, rtc.now().isValid());
  } else {
    Serial.println("To set the clock type:   set 2026-12-06 14:30:00");
  }
}

// BOOT: start the power-off step (read every 20 ms to ignore contact bounce)
void checkBootButton() {
  static uint32_t lastRead = 0;
  static bool wasDown = false;
  if (millis() - lastRead < 20) return;
  lastRead = millis();
  bool down = digitalRead(BOOT_BUTTON) == LOW;
  if (down && !wasDown && settled) {
    prefs.putUInt("armed", rtc.now().unixtime());
    powerNote = "";
    result[I_POWER] = R_TODO;
    checklistChanged = true;
    Serial.println("\nPower-off step: unplug the ESP32 now, wait at least 30 s, plug it back in.");
  }
  wasDown = down;
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  delay(3000);   // after plugging back in, give the Serial Monitor time to reconnect
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  Wire.begin(RTC_SDA_PIN, RTC_SCL_PIN);
  prefs.begin("rtc_test");
  if (prefs.getString("build") != __DATE__ " " __TIME__) {   // a new upload starts the test over
    prefs.clear();
    prefs.putString("build", __DATE__ " " __TIME__);
  }
  result[I_POWER] = prefs.getUChar("pwr", R_TODO);
  powerNote = prefs.getString("note", "");
  Serial.println("\nDS3231 clock unit test");
}

void loop() {
  if (!found) {
    if (rtc.begin(&Wire)) startClock();
    else {
      Serial.println("DS3231 not found. Check the wiring: SDA -> 21, SCL -> 22, VCC -> 3.3V, GND.");
      delay(2000);
      return;
    }
  }
  if (!settled && millis() >= SETTLE_MS) finishStart();
  checkTicking();
  checkSerialCommand();
  checkBootButton();

  static uint32_t lastPrint = 0;
  if (millis() - lastPrint >= 60000) checklistChanged = true;   // the time, once a minute
  if (checklistChanged) {
    checklistChanged = false;
    lastPrint = millis();
    printChecklist();
  }
  delay(2);
}
