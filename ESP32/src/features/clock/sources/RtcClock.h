// Time from the DS3231 real-time clock module (I2C, pins in parameters.h).
// The module stores UTC; getTime() and setTime() use local time (TIME_ZONE), so summer time
// changes are right even without WiFi.
#pragma once
#include <RTClib.h>
#include "ClockSource.h"

class RtcClock : public ClockSource {
public:
  const char *name() override { return "RTC"; }
  bool begin() override;
  bool getTime(struct tm &now) override;   // false if the module is missing or lost the time
  bool setTime(const struct tm &now) override;
  bool setUtc(time_t utc);

private:
  RTC_DS3231 rtc;
  bool found = false;
};
