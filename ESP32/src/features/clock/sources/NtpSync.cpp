#include <Arduino.h>
#include <esp_sntp.h>
#include "NtpSync.h"

void NtpSync::begin(const char *tzRule) {
  configTzTime(tzRule, "pool.ntp.org");
}

void NtpSync::update() {
  if (millis() - lastCheck < 1000) return;
  lastCheck = millis();
  if (sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED) return;   // reads COMPLETED once per new sync
  Serial.println(rtc->setUtc(time(nullptr)) ? "NTP: RTC set from the internet" : "NTP: got the time, but no RTC");
}
