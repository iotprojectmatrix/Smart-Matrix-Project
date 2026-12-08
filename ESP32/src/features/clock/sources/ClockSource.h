// The contract for anything the clock can read the time from: the RTC module (RtcClock)
// or internet time over WiFi (WifiClock). All of them give LOCAL time, using TIME_ZONE.
#pragma once
#include <time.h>

class ClockSource {
public:
  virtual const char *name() = 0;                               // for the Serial Monitor, e.g. "RTC"
  virtual bool begin() = 0;                                     // start it; false if it isn't available
  virtual bool getTime(struct tm &now) = 0;                     // false if it doesn't know the time yet
  virtual bool setTime(const struct tm &now) { return false; }  // only sources that can be set (the RTC)
  virtual ~ClockSource() {}
};
