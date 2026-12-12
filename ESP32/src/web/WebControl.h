#pragma once

enum WebStopwatch { WEB_STOPWATCH_NONE, WEB_STOPWATCH_TOGGLE, WEB_STOPWATCH_RESET };
enum WebClock { WEB_CLOCK_NONE, WEB_CLOCK_NIGHT_ON, WEB_CLOCK_NIGHT_OFF, WEB_CLOCK_JUMP, WEB_CLOCK_COMET };
enum WebTimer { WEB_TIMER_NONE, WEB_TIMER_TOGGLE, WEB_TIMER_RESET, WEB_TIMER_PLUS, WEB_TIMER_MINUS };

void webBegin(const char *const *featureLabels, int featureCount, const int *currentFeature,
              const char *const *themeLabels, int themeCount, const int *currentTheme);
void webAddTimeZones(const char *const *labels, int count, const int *current);
void webUpdate();
int webTakeFeature();   // -1 if none
int webTakeTheme();     // -1 if none
int webTakeTimeZone();  // -1 if none
WebStopwatch webTakeStopwatch();
WebClock webTakeClock();
WebTimer webTakeTimer();
int webTakeTimerSeconds();   // a new time for the timer, -1 if none
