#pragma once
#include "RtcClock.h"

class NtpSync {
public:
  NtpSync(RtcClock *rtc) : rtc(rtc) {}
  void begin(const char *tzRule);
  void update();

private:
  RtcClock *rtc;
  uint32_t lastCheck = 0;
};
