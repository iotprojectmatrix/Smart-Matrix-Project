#include <Arduino.h>
#include "ReminderFeature.h"

void ReminderFeature::begin(MatrixPanel_I2S_DMA *p) {
  panel = p;
  text.begin(panel);
  dirty = true;
}

void ReminderFeature::end() {
  text.end();
  panel = nullptr;
}

void ReminderFeature::setList(const ReminderList &list) {
  reminders = list;
}

// Reads the clock once a minute, just after the minute starts, so each minute is checked exactly once
void ReminderFeature::tick() {
  uint32_t ms = millis();
  if (confirming && ms - confirmedAt >= REMINDER_CONFIRM_MS) confirming = false;
  if (shown >= 0 && ms - pending[shown].since >= REMINDER_RING_MS) show(-1);
  for (int i = 0; i < count; i++)
    if (pending[i].state == REMINDER_SNOOZED && ms - pending[i].since >= REMINDER_SNOOZE_MS) {
      Reminder again = pending[i].reminder;
      ring(again);
      break;
    }

  if (ms - checkedAt < waitMs) return;
  checkedAt = ms;
  struct tm t;
  if (!clock->getTime(t)) {
    waitMs = 1000;
    return;
  }
  waitMs = (60 - t.tm_sec) * 1000;
  int minute = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
  if (minute == checkedMinute) return;   // millis() ran a little ahead of the clock: try again in a second
  checkedMinute = minute;

  for (int i = 0; i < reminders.count; i++) {
    Reminder &r = reminders.items[i];
    if (r.hour != t.tm_hour || r.minute != t.tm_min || (r.days && !(r.days >> t.tm_wday & 1))) continue;
    ring(r);
    if (r.days) continue;
    reminders.count--;   // a "once" reminder is done
    memmove(&r, &r + 1, (reminders.count - i) * sizeof(Reminder));
    i--;
    listChanged = true;
  }
}

// A reminder that is still missed or snoozed from before is replaced by this ring
void ReminderFeature::ring(const Reminder &reminder) {
  for (int i = 0; i < count; i++)
    if (!memcmp(&pending[i].reminder, &reminder, sizeof(Reminder))) remove(i--);
  if (count == REMINDER_MAX) remove(0);
  pending[count] = {reminder, nextId++, REMINDER_RINGING, 0, 0, 0};
  Serial.printf("Reminder: \"%s\"\n", reminder.text);
  show(count++);
}

// i = -1: nothing. One still ringing on the panel was missed.
void ReminderFeature::show(int i) {
  if (shown >= 0 && pending[shown].state == REMINDER_RINGING) {
    pending[shown].state = REMINDER_MISSED;
    Serial.printf("Reminder: missed \"%s\"\n", pending[shown].reminder.text);
  }
  shown = i;
  if (i >= 0) {
    pending[i].since = millis();
    confirming = false;
    wantsPanel = true;
  }
  changed();
}

void ReminderFeature::showFirstMissed() {
  for (int i = 0; i < count; i++)
    if (pending[i].state == REMINDER_MISSED) return show(i);
}

void ReminderFeature::remove(int i) {
  count--;
  memmove(&pending[i], &pending[i + 1], (count - i) * sizeof(ReminderAlert));
  if (shown == i) shown = -1;
  else if (shown > i) shown--;
  changed();
}

int ReminderFeature::find(uint16_t id) {
  for (int i = 0; i < count; i++)
    if (pending[i].id == id) return i;
  return -1;   // already gone: the web page was old
}

bool ReminderFeature::takeShow() {
  bool news = wantsPanel;
  wantsPanel = false;
  return news;
}

bool ReminderFeature::takeListChanged() {
  bool news = listChanged;
  listChanged = false;
  return news;
}

bool ReminderFeature::takeAlertsChanged() {
  bool news = alertsChanged;
  alertsChanged = false;
  return news;
}

bool ReminderFeature::boot() {
  if (panel && shown >= 0) {
    dismiss(pending[shown].id);
    return true;
  }
  int before = shown;
  showFirstMissed();
  return shown != before;
}

void ReminderFeature::dismiss(uint16_t id) {
  int i = find(id);
  if (i < 0) return;
  bool wasShown = i == shown;
  remove(i);
  if (wasShown) showFirstMissed();
}

void ReminderFeature::dismissAll() {
  count = 0;
  shown = -1;
  changed();
}

void ReminderFeature::snooze(uint16_t id) {
  int i = find(id);
  if (i < 0) return;
  ReminderAlert &a = pending[i];
  if (i == shown) {
    shown = -1;
    confirming = true;
    confirmedAt = millis();
    confirmColor = a.reminder.color;
  }
  struct tm t = {};
  clock->getTime(t);
  int until = (t.tm_hour * 60 + t.tm_min + (t.tm_sec * 1000 + REMINDER_SNOOZE_MS) / 60000) % 1440;
  a.state = REMINDER_SNOOZED;
  a.since = millis();
  a.untilHour = until / 60;
  a.untilMinute = until % 60;
  changed();
  Serial.printf("Reminder: snoozed \"%s\" until %02d:%02d\n", a.reminder.text, a.untilHour, a.untilMinute);
}

void ReminderFeature::update() {
  if (shown < 0 && !confirming) return;   // over: loop() takes the panel back
  bool bell = shown < 0 || pending[shown].state != REMINDER_RINGING ||
              (millis() - pending[shown].since) / REMINDER_BLINK_MS % 2 == 0;
  if (dirty) {
    dirty = false;
    int index = shown < 0 ? confirmColor : pending[shown].reminder.color;
    text.setText(shown < 0 ? REMINDER_SNOOZED_TEXT : pending[shown].reminder.text);
    text.setColor(index);
    color = panel->color565(TEXT_COLORS[index].r, TEXT_COLORS[index].g, TEXT_COLORS[index].b);
    panel->fillRect(0, 0, panel->width(), REMINDER_TEXT_TOP, 0);
    bellShown = !bell;
  }
  if (bell != bellShown) {
    bellShown = bell;
    panel->drawBitmap((panel->width() - REMINDER_BELL_W) / 2, REMINDER_BELL_Y, REMINDER_BELL,
                      REMINDER_BELL_W, REMINDER_BELL_H, bell ? color : 0);
  }
  text.update();
}

int ReminderFeature::dotCount() {
  int dots = 0;
  for (int i = 0; i < count; i++) dots += dotted(i);
  return min(dots, REMINDER_DOTS);
}

// Oldest on the right
void ReminderFeature::drawDots(MatrixPanel_I2S_DMA *panel) {
  uint32_t half = REMINDER_PULSE_MS / 2;
  uint32_t t = millis() % REMINDER_PULSE_MS;
  int pulse = REMINDER_PULSE_MIN + (255 - REMINDER_PULSE_MIN) * (t < half ? t : REMINDER_PULSE_MS - t) / half;
  int x = REMINDER_DOT_X;
  for (int i = 0; i < count && x > REMINDER_DOT_X - REMINDER_DOTS * REMINDER_DOT_GAP; i++) {
    if (!dotted(i)) continue;
    int level = pending[i].state == REMINDER_MISSED ? pulse : REMINDER_SNOOZED_LEVEL;
    const TextColor &c = TEXT_COLORS[pending[i].reminder.color];
    panel->drawRect(x - 1, REMINDER_DOT_Y - 1, 4, 4, 0);
    panel->fillRect(x, REMINDER_DOT_Y, 2, 2, panel->color565(c.r * level / 255, c.g * level / 255, c.b * level / 255));
    x -= REMINDER_DOT_GAP;
  }
}
