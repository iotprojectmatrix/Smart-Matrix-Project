#include <Arduino.h>
#include <Wire.h>
#include "RtcClock.h"
#include "../../../../parameters.h"

bool RtcClock::begin() {
  Wire.begin(RTC_SDA_PIN, RTC_SCL_PIN);
  found = rtc.begin(&Wire);
  return found;
}

bool RtcClock::getTime(struct tm &now) {
  if (!found || rtc.lostPower()) return false;   // lostPower: the clock stopped, its time is wrong
  time_t utc = rtc.now().unixtime();
  localtime_r(&utc, &now);                       // UTC -> local time
  return true;
}

bool RtcClock::setTime(const struct tm &now) {
  struct tm local = now;
  return setUtc(mktime(&local));                 // local time -> UTC
}

bool RtcClock::setUtc(time_t utc) {
  if (!found) return false;
  rtc.adjust(DateTime((uint32_t)utc));           // also clears the "clock stopped" flag
  return true;
}
