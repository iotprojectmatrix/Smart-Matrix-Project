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
  dirty = true;
}

// Reads the clock once a minute, just after the minute starts, so each minute is checked exactly once
bool ReminderFeature::tick() {
  if (ringing && millis() - rangAt >= REMINDER_RING_MS) {
    ringing = false;
    missedColor = alert.color;
    dirty = true;
    Serial.printf("Reminder: missed \"%s\"\n", alert.text);
  }
  if (snoozing && millis() - snoozedAt >= REMINDER_SNOOZE_MS) {
    snoozing = false;
    ring(snoozed);
    return true;
  }

  if (millis() - checkedAt < waitMs) return false;
  checkedAt = millis();
  struct tm t;
  if (!clock->getTime(t)) {
    waitMs = 1000;
    return false;
  }
  waitMs = (60 - t.tm_sec) * 1000;
  int minute = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
  if (minute == checkedMinute) return false;   // millis() ran a little ahead of the clock: try again in a second
  checkedMinute = minute;
  now = t;

  bool rang = false;
  for (int i = 0; i < reminders.count; i++) {
    Reminder &r = reminders.items[i];
    if (r.hour != t.tm_hour || r.minute != t.tm_min || (r.days && !(r.days >> t.tm_wday & 1))) continue;
    ring(r);
    rang = true;
    if (r.days) continue;
    reminders.count--;   // a "once" reminder is done
    memmove(&r, &r + 1, (reminders.count - i) * sizeof(Reminder));
    i--;
  }
  return rang;
}

void ReminderFeature::ring(const Reminder &reminder) {
  if (ringing) missedColor = alert.color;   // the one before it is still unanswered
  alert = reminder;
  ringing = true;
  rangAt = millis();
  dirty = true;
  Serial.printf("Reminder: \"%s\"\n", alert.text);
}

bool ReminderFeature::dismiss() {
  if (!ringing && !missed()) return false;
  ringing = false;
  missedColor = -1;
  dirty = true;
  return true;
}

void ReminderFeature::snooze() {
  if (!dismiss()) return;
  snoozed = alert;
  snoozing = true;
  snoozedAt = millis();
}

int ReminderFeature::minutesUntil(const Reminder &r) {
  int at = r.hour * 60 + r.minute - (now.tm_hour * 60 + now.tm_min);
  int day = 0;
  while (at + day * 1440 <= 0 || (r.days && !(r.days >> (now.tm_wday + day) % 7 & 1))) day++;
  return at + day * 1440;
}

// Ringing: its text. Otherwise the next one to ring, with its time.
void ReminderFeature::showText() {
  int index = REMINDER_DEFAULT_COLOR;
  if (ringing) {
    text.setText(alert.text);
    index = alert.color;
  } else if (reminders.count == 0) {
    text.setText("No reminders");
  } else {
    const Reminder *next = &reminders.items[0];
    for (int i = 1; i < reminders.count; i++)
      if (minutesUntil(reminders.items[i]) < minutesUntil(*next)) next = &reminders.items[i];
    char line[sizeof(next->text) + 8];
    snprintf(line, sizeof(line), "%02d:%02d\n%s", next->hour, next->minute, next->text);
    text.setText(line);
    index = next->color;
  }
  text.setColor(index);
  color = panel->color565(TEXT_COLORS[index].r, TEXT_COLORS[index].g, TEXT_COLORS[index].b);
}

void ReminderFeature::update() {
  bool bell = !ringing || (millis() - rangAt) / REMINDER_BLINK_MS % 2 == 0;
  if (dirty) {
    dirty = false;
    showText();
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

void ReminderFeature::drawDot(MatrixPanel_I2S_DMA *panel) {
  uint32_t half = REMINDER_PULSE_MS / 2;
  uint32_t t = millis() % REMINDER_PULSE_MS;
  int level = REMINDER_PULSE_MIN + (255 - REMINDER_PULSE_MIN) * (t < half ? t : REMINDER_PULSE_MS - t) / half;
  const TextColor &c = TEXT_COLORS[missedColor];
  panel->drawRect(REMINDER_DOT_X - 1, REMINDER_DOT_Y - 1, 4, 4, 0);
  panel->fillRect(REMINDER_DOT_X, REMINDER_DOT_Y, 2, 2, panel->color565(c.r * level / 255, c.g * level / 255, c.b * level / 255));
}
