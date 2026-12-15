// Reminders set on the web page. At its time a reminder rings from any feature (loop() brings it to the panel):
// a blinking bell and its text, laid out by the text feature. Nobody answers in REMINDER_RING_MS: it's missed,
// and drawDot() marks it over every feature until someone dismisses it. Opened as a feature, it shows the next one.
#pragma once
#include "../../Feature.h"
#include "../clock/sources/ClockSource.h"
#include "../text/TextFeature.h"
#include "ReminderAssets.h"

class ReminderFeature : public Feature {
public:
  ReminderFeature(ClockSource *clock) : clock(clock) { text.setTop(REMINDER_TEXT_TOP); }
  const char *name() override { return "reminder"; }
  void begin(MatrixPanel_I2S_DMA *panel) override;
  void update() override;
  void end() override;
  bool alerting() override { return ringing; }

  const ReminderList &list() { return reminders; }
  void setList(const ReminderList &list);
  bool tick();      // call from loop() whatever is on the panel: true when a reminder starts ringing
  bool dismiss();   // the ringing reminder and the missed dot. False if there was neither
  void snooze();    // the ringing or missed reminder rings again in REMINDER_SNOOZE_MS
  bool missed() { return missedColor >= 0; }
  void drawDot(MatrixPanel_I2S_DMA *panel);   // call after every frame while missed()

private:
  void ring(const Reminder &reminder);
  void showText();
  int minutesUntil(const Reminder &reminder);

  MatrixPanel_I2S_DMA *panel = nullptr;
  ClockSource *clock;
  TextFeature text;
  ReminderList reminders = {};

  struct tm now = {};        // the last minute checked
  int checkedMinute = -1;
  uint32_t checkedAt = 0;
  uint32_t waitMs = 0;       // until the next minute starts

  bool ringing = false;
  Reminder alert = {};       // ringing now, or the last one that rang
  uint32_t rangAt = 0;
  bool snoozing = false;
  Reminder snoozed = {};
  uint32_t snoozedAt = 0;
  int missedColor = -1;      // -1: nothing missed

  bool dirty = true;         // draw everything on the next update()
  uint16_t color = 0;
  bool bellShown = false;
};
