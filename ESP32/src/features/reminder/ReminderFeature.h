// Reminders set on the web page. They run in the background: not a mode, only on the panel when one rings
// (loop() brings it up): a blinking bell and its text, laid out by the text feature. Nobody answers in
// REMINDER_RING_MS: it's missed, and a dot marks it over every feature. BOOT shows the missed ones one by one
// and dismisses them. A snoozed one rings again after REMINDER_SNOOZE_MS and keeps a dim dot until then.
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
  bool alerting() override { return shown >= 0 || confirming; }

  const ReminderList &list() { return reminders; }
  void setList(const ReminderList &list);
  void tick();                // call from loop() whatever is on the panel
  bool takeShow();            // true once each time it needs the panel
  bool takeListChanged();     // a "once" reminder rang and is gone: save the list
  bool takeAlertsChanged();   // ringing, missed or snoozed ones changed: tell the web page
  const ReminderAlert *alerts() { return pending; }
  int alertCount() { return count; }

  bool boot();                // dismiss the one on the panel, or show a missed one. False if there was neither
  void dismiss(uint16_t id);  // the next missed one comes up if this one was on the panel
  void dismissAll();
  void snooze(uint16_t id);   // "Snoozed 5 min" on the panel if it was there

  int dotCount();
  void drawDots(MatrixPanel_I2S_DMA *panel);   // call after every frame

private:
  void ring(const Reminder &reminder);
  void show(int i);
  void showFirstMissed();
  void remove(int i);
  int find(uint16_t id);
  bool dotted(int i) { return i != shown; }   // missed or snoozed: only the one on the panel rings
  void changed() { alertsChanged = dirty = true; }

  MatrixPanel_I2S_DMA *panel = nullptr;
  ClockSource *clock;
  TextFeature text;
  ReminderList reminders = {};
  bool listChanged = false;

  int checkedMinute = -1;
  uint32_t checkedAt = 0;
  uint32_t waitMs = 0;       // until the next minute starts

  ReminderAlert pending[REMINDER_MAX] = {};   // oldest first
  int count = 0;
  uint16_t nextId = 1;
  int shown = -1;            // the one on the panel, -1 if none
  bool wantsPanel = false;
  bool alertsChanged = false;
  bool confirming = false;   // "Snoozed 5 min" on the panel
  uint32_t confirmedAt = 0;
  int confirmColor = 0;

  bool dirty = true;         // draw everything on the next update()
  uint16_t color = 0;
  bool bellShown = false;
};
