#pragma once
#include <Arduino.h>
#include "../features/reminder/ReminderAssets.h"
#include "../features/image/ImageStore.h"

enum WebStopwatch { WEB_STOPWATCH_NONE, WEB_STOPWATCH_TOGGLE, WEB_STOPWATCH_RESET };
enum WebClock { WEB_CLOCK_NONE, WEB_CLOCK_NIGHT_ON, WEB_CLOCK_NIGHT_OFF, WEB_CLOCK_JUMP, WEB_CLOCK_COMET };
enum WebTimer { WEB_TIMER_NONE, WEB_TIMER_TOGGLE, WEB_TIMER_RESET };
enum WebReminder { WEB_REMINDER_NONE, WEB_REMINDER_DISMISS, WEB_REMINDER_SNOOZE, WEB_REMINDER_DISMISS_ALL };
struct WebReminderAction {
  WebReminder what = WEB_REMINDER_NONE;
  uint16_t id = 0;   // which ReminderAlert
};

enum WebMedia { WEB_IMAGE, WEB_GIF };
enum WebImage { WEB_IMAGE_NONE, WEB_IMAGE_SHOW, WEB_IMAGE_DELETE, WEB_IMAGE_SAVE };
struct WebImageAction {
  WebImage what = WEB_IMAGE_NONE;
  WebMedia kind = WEB_IMAGE;
  String name;
  uint8_t *data = nullptr;   // WEB_IMAGE_SAVE: len bytes of the file from malloc(), for the taker to free()
  size_t at = 0;             // where they go in the file
  size_t len = 0;
  bool last = true;          // the file is complete with them
};

// The slideshow form on the web page
struct WebSlideshow {
  bool on = false;
  int seconds = 5;
  String picks = "/";   // the images in it: "/cat/dog/"
};

// The text form on the web page
struct WebText {
  String text;           // UTF-8, as typed
  int color = 0;         // index in TEXT_COLORS (TextAssets.h)
  int speed = 0;         // index in TEXT_SPEEDS
  bool scroll = false;   // scroll even when it fits
};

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
void webSetText(const WebText &text);   // what the text form shows when the page opens (at start-up: the saved text)
bool webTakeText(WebText &text);        // true once for each text sent from the page
void webSetReminders(const ReminderList &list);   // what the reminder forms show
bool webTakeReminders(ReminderList &list);        // true once for each change made on the page
void webSetReminderAlerts(const ReminderAlert *alerts, int count);   // ringing, missed and snoozed, with their buttons
WebReminderAction webTakeReminderAction();
void webSetStores(ImageStore *images, ImageStore *gifs);   // where the lists find each file's size
void webSetImages(WebMedia kind, const std::vector<String> &names, const String &shown);
WebImageAction webTakeImageAction();
void webSetSlideshow(WebMedia kind, const WebSlideshow &slideshow);
bool webTakeSlideshow(WebMedia kind, WebSlideshow &slideshow);
bool webTakeNewGame();   // true once for each New game press
