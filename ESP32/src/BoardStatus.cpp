#include <LittleFS.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mutex>
#include <time.h>
#include "BoardStatus.h"

// Kept through a crash or a restart by code (not through a power cut), so after a restart the page
// can still show how low the memory got before it
RTC_NOINIT_ATTR static uint32_t keptMagic, keptLowFree, keptLowBlock, keptUptime;
RTC_NOINIT_ATTR static char keptStep[40];   // what the board was doing, like "showing the clock"
// Filled in at the moment of a crash, and when a memory request fails
RTC_NOINIT_ATTR static uint32_t crashMagic, crashCore, crashTraceLen, crashTrace[16];
RTC_NOINIT_ATTR static char crashReason[64], crashTask[16];
RTC_NOINIT_ATTR static uint32_t failCount, failSize, failUptime;
RTC_NOINIT_ATTR static char failTask[16];
RTC_NOINIT_ATTR static uint32_t crashesInARow;   // crashes, each within a minute of the start before it
static const uint32_t MAGIC = 0x4D454D31;
static const uint32_t CRASH_MAGIC = 0x43525348;

static std::mutex lock;
static Preferences saved;   // the last crash report, kept in flash until the page's Clear button
static String lastCrash, lastCrashAt;
static bool crashNeedsDate = false;
static const char *loopReason = nullptr;   // set when the board crashed again right after a restart
static const uint32_t CRASH_FORGET_MS = 60000;   // running this long without a crash: the next crash is a new one
static String before;    // the memory before the last restart, "" if unknown
static String problem;   // the last problem, "" if none
static bool saving = false;
static uint32_t lowBlock = UINT32_MAX;

static const char *startReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_EXT: return "the reset button";
    case ESP_RST_SW: return "a restart by the code";
    case ESP_RST_PANIC: return "a crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "the watchdog: the code got stuck";
    case ESP_RST_BROWNOUT: return "a power dip (brownout)";
    default: return "an unknown reason";
  }
}

static String quoted(String text) {
  text.replace("\"", "'");
  return "\"" + text + "\"";
}

static void copyText(char *to, size_t size, const char *from) {
  size_t i = 0;
  if (from)
    for (; i + 1 < size && from[i]; i++) to[i] = from[i];
  to[i] = '\0';
}

// The core calls this in the middle of a crash, just before the restart: no Serial, no memory, just notes
static void onCrash(arduino_panic_info_t *info, void *) {
  crashMagic = CRASH_MAGIC;
  crashCore = info->core;
  copyText(crashReason, sizeof(crashReason), info->reason);
  TaskHandle_t task = xTaskGetCurrentTaskHandleForCore(info->core);
  copyText(crashTask, sizeof(crashTask), task ? pcTaskGetName(task) : "?");
  crashTraceLen = info->backtrace_len < 16 ? info->backtrace_len : 16;
  for (uint32_t i = 0; i < crashTraceLen; i++) crashTrace[i] = info->backtrace[i];
}

// A request for memory that couldn't be met (some of them the code handles, like the GIF player's)
static void onMemoryFailed(size_t size, uint32_t, const char *) {
  failCount++;
  failSize = size;
  failUptime = millis();
  copyText(failTask, sizeof(failTask), pcTaskGetName(nullptr));
}

static String duration(uint32_t s) {
  return s >= 3600 ? String(s / 3600) + " h " + String(s / 60 % 60) + " min" : s >= 60 ? String(s / 60) + " min " + String(s % 60) + " s" : String(s) + " s";
}

static String hex(uint32_t v) {
  char text[12];
  snprintf(text, sizeof(text), "0x%08x", (unsigned)v);
  return text;
}

static String failedText(uint32_t count, uint32_t size, const char *task) {
  return String(count) + (count == 1 ? " memory request" : " memory requests") + " failed, the last one for " +
         String(size) + " bytes (task " + task + ")";
}

void boardStatusBegin() {
  esp_reset_reason_t why = esp_reset_reason();
  bool kept = why != ESP_RST_POWERON && keptMagic == MAGIC;   // the notes in RTC memory are from before this start
  keptStep[sizeof(keptStep) - 1] = '\0';
  crashReason[sizeof(crashReason) - 1] = crashTask[sizeof(crashTask) - 1] = failTask[sizeof(failTask) - 1] = '\0';
  if (kept) {
    if (keptStep[0]) before = String("it was ") + keptStep;
    if (keptLowBlock != UINT32_MAX)
      before += String(before.length() ? ", " : "") + "lowest free memory " + String(keptLowFree / 1024) +
                " KB, smallest biggest block " + String(keptLowBlock / 1024) + " KB";
  }

  saved.begin("board");
  bool crashed = why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT ||
                 why == ESP_RST_BROWNOUT;
  // Crashed again within a minute of the last start: setup() stops and shows why, instead of restarting forever
  crashesInARow = crashed && kept ? crashesInARow + 1 : 0;
  if (crashesInARow >= 2) loopReason = why == ESP_RST_BROWNOUT ? "POWER DIP" : failCount ? "NO MEMORY" : "ERROR";
  if (crashed) {   // write it down in flash: the page shows it even after a power cut
    String report = String("Started after ") + startReason() + ".";
    if (kept) report += " It had been running for " + duration(keptUptime / 1000) + (before.length() ? "; " + before : "") + ".";
    if (why == ESP_RST_PANIC && crashMagic == CRASH_MAGIC) {
      report += String(" Crash: ") + crashReason + " (core " + String(crashCore) + ", task " + crashTask + "). Backtrace:";
      for (uint32_t i = 0; i < crashTraceLen; i++) report += " " + hex(crashTrace[i]);
      report += ". Code check: loop at " + hex((uint32_t)(void *)&loop) + ".";
    }
    if (kept && failCount)
      report += " " + failedText(failCount, failSize, failTask) + ", " +
                String(keptUptime > failUptime ? (keptUptime - failUptime) / 1000.0f : 0, 1) + " s before the end.";
    saved.putString("crash", report);
    saved.remove("crashAt");
    crashNeedsDate = true;
    Serial.printf("Board: %s\n", report.c_str());
  } else {
    Serial.printf("Board: started after %s\n", startReason());
    if (before.length()) Serial.printf("Board: before that, %s\n", before.c_str());
  }
  lastCrash = saved.getString("crash", "");
  lastCrashAt = saved.getString("crashAt", "");

  crashMagic = 0;
  failCount = 0;
  keptMagic = MAGIC;
  keptLowFree = keptLowBlock = UINT32_MAX;
  keptUptime = 0;
  boardStatusStep("starting");
  set_arduino_panic_handler(onCrash, nullptr);
  heap_caps_register_failed_alloc_callback(onMemoryFailed);
}

void boardStatusUpdate() {
  static uint32_t last = 0;
  if (millis() - last < 200) return;
  last = millis();
  uint32_t block = ESP.getMaxAllocHeap();
  if (block < lowBlock) lowBlock = block;
  keptLowFree = ESP.getMinFreeHeap();
  keptLowBlock = lowBlock;
  keptUptime = millis();
  if (crashesInARow && keptUptime > CRASH_FORGET_MS) crashesInARow = 0;

  // The crash report gets the date once the clock knows it (the internet time comes a little after the start)
  time_t now = time(nullptr);
  if (crashNeedsDate && now > 1700000000) {
    crashNeedsDate = false;
    time_t started = now - millis() / 1000;
    struct tm t;
    localtime_r(&started, &t);
    char text[24];
    strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &t);
    saved.putString("crashAt", text);
    std::lock_guard<std::mutex> guard(lock);
    lastCrashAt = text;
  }
}

String boardStatusJson() {
  char numbers[160];
  snprintf(numbers, sizeof(numbers), "\"uptime\":%u,\"free\":%u,\"block\":%u,\"lowest\":%u,\"used\":%u,\"total\":%u",
           (unsigned)(millis() / 1000), (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMaxAllocHeap() / 1024),
           (unsigned)(ESP.getMinFreeHeap() / 1024), (unsigned)(LittleFS.usedBytes() / 1024),
           (unsigned)(LittleFS.totalBytes() / 1024));
  String failed = failCount ? failedText(failCount, failSize, failTask) : String();
  std::lock_guard<std::mutex> guard(lock);
  return String("{") + numbers + ",\"started\":" + quoted(startReason()) + ",\"before\":" + quoted(before) +
         ",\"saving\":" + (saving ? "true" : "false") + ",\"problem\":" + quoted(problem) +
         ",\"failed\":" + quoted(failed) + ",\"crash\":" + quoted(lastCrash) + ",\"crashAt\":" + quoted(lastCrashAt) + "}";
}

void boardStatusUploadStart() {
  std::lock_guard<std::mutex> guard(lock);
  saving = true;
  problem = "";
}

void boardStatusUploadDone() {
  std::lock_guard<std::mutex> guard(lock);
  saving = false;
}

void boardStatusProblem(const String &text) {
  Serial.println(text);
  std::lock_guard<std::mutex> guard(lock);
  problem = text;
}

void boardStatusStep(const char *step) {
  strlcpy(keptStep, step, sizeof(keptStep));
}

void boardStatusClearCrash() {
  crashNeedsDate = false;
  saved.remove("crash");
  saved.remove("crashAt");
  std::lock_guard<std::mutex> guard(lock);
  lastCrash = lastCrashAt = "";
}

const char *boardStatusCrashLoop() {
  return loopReason;
}

void boardStatusForgetCrashes() {
  crashesInARow = 0;
}
