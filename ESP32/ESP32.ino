/*
  Smart Matrix Display: firmware for the display's ESP32.
  Sets up the panel and WiFi once, then runs one feature at a time (the contract is in src/Feature.h).

  BOOT button: show and dismiss reminders, or switch to the next feature.
  Serial Monitor (115200): type  set YYYY-MM-DD HH:MM:SS  to set the RTC clock (local time).
  WiFi: copy SECRETS_template.h to SECRETS.h and fill in your WiFi name and password.
*/

#include <WiFi.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include "parameters.h"
#include "SECRETS.h"
#include "src/Feature.h"
#include "src/features/clock/ClockFeature.h"
#include "src/features/clock/sources/RtcClock.h"
#include "src/features/clock/sources/NtpSync.h"
#include "src/features/clock/themes/PlainTheme.h"
#include "src/features/clock/themes/mario/MarioTheme.h"
#include "src/features/clock/themes/digital/DigitalTheme.h"
#include "src/features/clock/themes/space/SpaceTheme.h"
#include "src/features/image/ImageFeature.h"
#include "src/features/gif/GifFeature.h"
#include "src/features/text/TextFeature.h"
#include "src/features/reminder/ReminderFeature.h"
#include "src/features/timer/TimerFeature.h"
#include "src/features/stopwatch/StopwatchFeature.h"
#include "src/features/game/GameFeature.h"
#include "src/controller/ControllerLink.h"
#include "src/web/WebControl.h"
#include "src/BoardStatus.h"

MatrixPanel_I2S_DMA *panel;   // THE panel: created once in setup(), shared by every feature

// ---- clock: time sources and themes
RtcClock rtcClock;
NtpSync ntpSync(&rtcClock);
MarioTheme marioTheme;
DigitalTheme digitalTheme;
DigitalTheme lowPowerTheme(0xF800, true);   // pure red, the time only
SpaceTheme spaceTheme;
ClockTheme *themes[] = {&marioTheme, &digitalTheme, &spaceTheme, &lowPowerTheme};
const char *themeLabels[] = {"Mario", "Digital", "Space", "Digital (low power)"};
const int THEME_COUNT = sizeof(themes) / sizeof(themes[0]);
int currentTheme = 0;

const char *zoneRules[] = {TIME_ZONE, "UTC0", "GMT0BST,M3.5.0/1,M10.5.0", "CET-1CEST,M3.5.0,M10.5.0/3",
                           "<+04>-4", "JST-9", "EST5EDT,M3.2.0,M11.1.0", "PST8PDT,M3.2.0,M11.1.0"};
const char *zoneLabels[] = {"Israel", "UTC", "London", "Paris / Berlin",
                            "Dubai", "Tokyo", "New York", "Los Angeles"};
const int ZONE_COUNT = sizeof(zoneRules) / sizeof(zoneRules[0]);
int currentZone = 0;
Preferences settings;

// ---- every feature: the modes in the order the BOOT button goes through them, then the reminders,
// which only come up when one rings
ClockFeature clockFeature(&rtcClock, themes[0]);
ImageStore imageStore(LittleFS, "/img");
ImageStore gifStore(LittleFS, "/gif");
ImageFeature imageFeature(imageStore);
WebSlideshow slideshow, gifSlideshow;
GifFeature gifFeature(gifStore);
TextFeature textFeature;
ReminderFeature reminderFeature(&rtcClock);
TimerFeature timerFeature;
StopwatchFeature stopwatchFeature;
GameFeature gameFeature;

Feature *features[] = {&clockFeature, &imageFeature, &gifFeature, &textFeature,
                       &timerFeature, &stopwatchFeature, &gameFeature, &reminderFeature};
const char *modeLabels[] = {"Clock", "Image", "GIF", "Text", "Timer", "Stopwatch", "Game 99"};
const int FEATURE_COUNT = sizeof(features) / sizeof(features[0]);
const int MODE_COUNT = sizeof(modeLabels) / sizeof(modeLabels[0]);
const int START_FEATURE = 0;   // the clock
int current = -1;              // the running feature, -1 before the first one starts
int alertFrom = -1;            // the feature an alert (TIME UP, a reminder) took the panel from, -1 if none

void startFeature(int index) {
  alertFrom = -1;   // a feature was chosen: nothing to go back to
  if (current >= 0) features[current]->end();
  current = index;
  panel->clearScreen();
  Serial.printf("Feature: %s\n", features[current]->name());
  char step[40];
  snprintf(step, sizeof(step), "showing the %s", features[current]->name());
  boardStatusStep(step);
  features[current]->begin(panel);
}

// Brings a feature onto the panel, if it isn't there already
void showFeature(Feature *feature) {
  if (features[current] == feature) return;
  for (int i = 0; i < FEATURE_COUNT; i++)
    if (features[i] == feature) startFeature(i);
}

void setupPanel() {
  HUB75_I2S_CFG::i2s_pins pins = PANEL_PINS;
  HUB75_I2S_CFG cfg(PANEL_WIDTH, PANEL_HEIGHT, PANEL_CHAIN, pins);
  cfg.clkphase = PANEL_CLKPHASE;
  panel = new MatrixPanel_I2S_DMA(cfg);
  if (!panel->begin()) {
    Serial.println("The panel didn't start (not enough memory?)");
    while (true) delay(1000);
  }
  panel->setBrightness8(BRIGHTNESS);
}

// Why the last connection attempt failed. Set by the WiFi task, printed by checkWiFi().
volatile uint8_t wifiFailReason = 0;

void onWiFiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  wifiFailReason = info.wifi_sta_disconnected.reason;
}

// Starts connecting in the background: nothing waits for it. checkWiFi() reports how it goes.
void setupWiFi() {
  if (strlen(WIFI_SSID) == 0) {
    Serial.println("WiFi: no name in SECRETS.h, running without WiFi");
    return;
  }
  WiFi.onEvent(onWiFiEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("WiFi: connecting to %s...\n", WIFI_SSID);
}

void checkWiFi() {
  if (strlen(WIFI_SSID) == 0) return;
  static bool wasConnected = false;
  static uint8_t shownReason = 0;
  static uint32_t lastTry = 0;

  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !wasConnected) {
    Serial.printf("WiFi: connected to %s, IP %s, channel %d\n",
                  WIFI_SSID, WiFi.localIP().toString().c_str(), WiFi.channel());
    shownReason = 0;
  }
  wasConnected = connected;
  if (connected) return;

  uint8_t reason = wifiFailReason;
  if (reason && reason != shownReason) {   // print each new reason once
    shownReason = reason;
    const char *hint = "";
    if (reason == WIFI_REASON_NO_AP_FOUND) hint = ": network not found. Check the name, and that it's 2.4 GHz";
    if (reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
        reason == WIFI_REASON_HANDSHAKE_TIMEOUT) hint = ": check the password";
    Serial.printf("WiFi: not connected (%s)%s\n", WiFi.disconnectReasonName((wifi_err_reason_t)reason), hint);
  }
  if (millis() - lastTry >= 15000) {   // keep trying every 15 s, also when the ESP32 would give up
    lastTry = millis();
    WiFi.reconnect();
  }
}

// Short press: dismiss the reminder on the panel, show a missed one, or go to the next mode
void checkBootButton() {
  static bool wasDown = false;
  static uint32_t lastChange = 0;
  bool down = digitalRead(BOOT_BUTTON) == LOW;
  if (down == wasDown || millis() - lastChange < 50) return;   // no change, or still bouncing
  wasDown = down;
  lastChange = millis();
  if (down && !reminderFeature.boot()) startFeature((current + 1) % MODE_COUNT);
}

void setTimeZone(int zone) {
  currentZone = zone;
  setenv("TZ", zoneRules[zone], 1);
  tzset();
}

// TIME UP and reminders come to the front from any feature. When they're over, the panel goes back.
void startAlert(Feature *alert) {
  int from = alertFrom >= 0 ? alertFrom : current;   // an alert over an alert: go back to where the first came from
  showFeature(alert);
  if (features[from] != alert) alertFrom = from;
}

// Flash keeps the reminders, and the web page shows them
void saveReminders() {
  settings.putBytes("reminders", &reminderFeature.list(), sizeof(ReminderList));
  webSetReminders(reminderFeature.list());
}

void checkAlerts() {
  if (timerFeature.takeTimeUp()) startAlert(&timerFeature);
  reminderFeature.tick();
  if (reminderFeature.takeShow()) startAlert(&reminderFeature);
  if (reminderFeature.takeListChanged()) saveReminders();   // a "once" reminder is gone now
  if (reminderFeature.takeAlertsChanged()) webSetReminderAlerts(reminderFeature.alerts(), reminderFeature.alertCount());
  if (alertFrom >= 0 && !features[current]->alerting()) startFeature(alertFrom);
}

// Missed and snoozed reminders leave dots over whatever feature is on the panel. When one goes, the feature draws itself again.
void drawReminderDots() {
  static int shown = 0;
  int dots = reminderFeature.dotCount();
  if (dots < shown) {
    panel->fillRect(REMINDER_DOT_X + REMINDER_DOT_GAP - 1 - shown * REMINDER_DOT_GAP, REMINDER_DOT_Y - 1,
                    shown * REMINDER_DOT_GAP, 4, 0);
    features[current]->redraw(panel);
  }
  shown = dots;
  reminderFeature.drawDots(panel);
}

// Timer buttons on the web page: any of them also brings the timer onto the panel
void checkWebTimer() {
  int seconds = webTakeTimerSeconds();
  WebTimer todo = webTakeTimer();
  if (seconds < 0 && todo == WEB_TIMER_NONE) return;
  alertFrom = -1;   // someone is using the timer: keep it on the panel
  if (features[current] != &timerFeature) {
    for (int i = 0; i < FEATURE_COUNT; i++)
      if (features[i] == &timerFeature) startFeature(i);
  }
  if (seconds >= 0) timerFeature.setSeconds(seconds);
  if (todo == WEB_TIMER_TOGGLE) timerFeature.startStop();
  if (todo == WEB_TIMER_RESET) timerFeature.reset();
}

// Text: the web page sends it, the panel shows it, and flash keeps it for the next power-on
void applyText(const WebText &text) {
  textFeature.setText(text.text.c_str());
  textFeature.setColor(text.color);
  textFeature.setSpeed(text.speed);
  textFeature.setScroll(text.scroll);
}

void loadText() {
  WebText text;
  text.text = settings.isKey("text") ? settings.getString("text") : String(TEXT_DEFAULT);
  text.color = constrain(settings.getInt("textColor", TEXT_DEFAULT_COLOR), 0, TEXT_COLOR_COUNT - 1);
  text.speed = constrain(settings.getInt("textSpeed", TEXT_DEFAULT_SPEED), 0, TEXT_SPEED_COUNT - 1);
  text.scroll = settings.getBool("textScroll", false);
  applyText(text);
  webSetText(text);
}

void checkWebText() {
  WebText text;
  if (!webTakeText(text)) return;
  applyText(text);
  showFeature(&textFeature);
  settings.putString("text", text.text);
  settings.putInt("textColor", text.color);
  settings.putInt("textSpeed", text.speed);
  settings.putBool("textScroll", text.scroll);
  Serial.printf("Text: \"%s\"\n", text.text.c_str());
}

void loadReminders() {
  ReminderList list = {};
  settings.getBytes("reminders", &list, sizeof(list));
  reminderFeature.setList(list);
  webSetReminders(list);
}

void loadImages() {
  imageFeature.setImage(settings.getString("image"));
  gifFeature.setGif(settings.getString("gif"));
  webSetImages(WEB_IMAGE, imageStore.list(), imageFeature.shown());
  webSetImages(WEB_GIF, gifStore.list(), gifFeature.shown());
  slideshow.on = settings.getBool("slideOn", slideshow.on);
  slideshow.seconds = settings.getInt("slideSec", slideshow.seconds);
  slideshow.picks = settings.getString("slidePicks", slideshow.picks);
  imageFeature.setSlideshow(slideshow.on, slideshow.seconds, slideshow.picks);
  webSetSlideshow(WEB_IMAGE, slideshow);
  gifSlideshow.on = settings.getBool("gslideOn", gifSlideshow.on);
  gifSlideshow.seconds = settings.getInt("gslideSec", gifSlideshow.seconds);
  gifSlideshow.picks = settings.getString("gslidePicks", gifSlideshow.picks);
  gifFeature.setSlideshow(gifSlideshow.on, gifSlideshow.seconds, gifSlideshow.picks);
  webSetSlideshow(WEB_GIF, gifSlideshow);
}

void checkWebSlideshow() {
  if (imageFeature.takeChanged()) webSetImages(WEB_IMAGE, imageStore.list(), imageFeature.shown());
  if (gifFeature.takeChanged()) webSetImages(WEB_GIF, gifStore.list(), gifFeature.shown());
  if (webTakeSlideshow(WEB_IMAGE, slideshow)) {
    imageFeature.setSlideshow(slideshow.on, slideshow.seconds, slideshow.picks);
    settings.putBool("slideOn", slideshow.on);
    settings.putInt("slideSec", slideshow.seconds);
    settings.putString("slidePicks", slideshow.picks);
    if (slideshow.on) showFeature(&imageFeature);
  }
  if (webTakeSlideshow(WEB_GIF, gifSlideshow)) {
    gifFeature.setSlideshow(gifSlideshow.on, gifSlideshow.seconds, gifSlideshow.picks);
    settings.putBool("gslideOn", gifSlideshow.on);
    settings.putInt("gslideSec", gifSlideshow.seconds);
    settings.putString("gslidePicks", gifSlideshow.picks);
    if (gifSlideshow.on) showFeature(&gifFeature);
  }
}

// While an upload comes in, the panel says so and the running feature waits
bool uploading = false;
uint32_t lastPieceMs = 0;

void showUploading(bool gif, size_t bytes) {
  if (!uploading) {
    uploading = true;
    boardStatusStep(gif ? "receiving a GIF" : "receiving an image");
    panel->clearScreen();
    panel->setFont(nullptr);
    panel->setTextSize(1);
    panel->setTextWrap(false);
  }
  lastPieceMs = millis();
  char line[12];
  snprintf(line, sizeof(line), "%s %u KB", gif ? "GIF" : "IMAGE", (unsigned)(bytes / 1024));
  panel->fillRect(0, 20, panel->width(), 24, 0);
  panel->setTextColor(panel->color565(255, 255, 255));
  panel->setCursor((panel->width() - 6 * 9) / 2, 20);   // "UPLOADING": 9 characters, 6 px each
  panel->print("UPLOADING");
  panel->setTextColor(panel->color565(120, 120, 120));
  panel->setCursor((panel->width() - 6 * (int)strlen(line)) / 2, 34);
  panel->print(line);
}

// The board crashed again right after a restart: show why and wait for BOOT, instead of restarting forever.
// Nothing else starts (no WiFi, no features). The page's Board section has the full report afterwards.
void stopAfterCrashes(const char *reason) {
  Serial.printf("Board: crashed again right after a restart (%s). Stopped: press BOOT to try again.\n", reason);
  panel->clearScreen();
  panel->setFont(nullptr);
  panel->setTextSize(1);
  panel->setTextWrap(false);
  const char *lines[] = {"CRASHED", reason, "BOOT:", "TRY AGAIN"};
  const int y[] = {12, 26, 42, 52};
  const uint16_t colors[] = {panel->color565(255, 40, 40), panel->color565(255, 200, 0), panel->color565(90, 90, 110),
                             panel->color565(90, 90, 110)};
  for (int i = 0; i < 4; i++) {
    panel->setTextColor(colors[i]);
    panel->setCursor((panel->width() - 6 * (int)strlen(lines[i])) / 2, y[i]);   // 6 px per character
    panel->print(lines[i]);
  }
  while (digitalRead(BOOT_BUTTON) == HIGH) delay(20);
  boardStatusForgetCrashes();
  ESP.restart();
}

// The pieces stopped coming (the page was closed, the connection dropped): bring back the running feature
void checkUploadTimeout() {
  if (!uploading || millis() - lastPieceMs < 10000) return;
  uploading = false;
  boardStatusUploadDone();
  startFeature(current);
}

void checkWebImage() {
  WebImageAction todo = webTakeImageAction();
  if (todo.what == WEB_IMAGE_NONE) return;
  bool gif = todo.kind == WEB_GIF;
  ImageStore &store = gif ? gifStore : imageStore;
  Feature *feature = gif ? (Feature *)&gifFeature : &imageFeature;
  bool active = features[current] == feature;
  if (active && gif) feature->end();   // a playing GIF keeps its file open
  bool show = todo.what == WEB_IMAGE_SHOW;
  if (todo.what == WEB_IMAGE_SAVE) {
    showUploading(gif, todo.at + todo.len);
    show = store.write(todo.name, todo.at, todo.data, todo.len, todo.last);
    free(todo.data);
    if (!show) boardStatusProblem(String(gif ? "GIF " : "Image ") + todo.name + " not saved: writing to the flash failed (" +
                                  String(LittleFS.usedBytes() / 1024) + " of " + String(LittleFS.totalBytes() / 1024) + " KB used)");
    else if (!todo.last) return;   // more pieces to come
    uploading = false;
  }
  if (todo.what == WEB_IMAGE_DELETE) store.remove(todo.name);
  if (show) {
    if (gif) gifFeature.setGif(todo.name);
    else imageFeature.setImage(todo.name);
    settings.putString(gif ? "gif" : "image", todo.name);
  }
  bool restart = gif ? show || active : active ? todo.what == WEB_IMAGE_DELETE && todo.name == imageFeature.shown() : show;
  if (restart) {   // an image already on the panel crossfades instead
    for (int i = 0; i < FEATURE_COUNT; i++)
      if (features[i] == feature) startFeature(i);
  } else if (todo.what == WEB_IMAGE_SAVE) {
    startFeature(current);   // bring back what the UPLOADING screen covered
  }
  webSetImages(todo.kind, store.list(), gif ? gifFeature.shown() : imageFeature.shown());
  if (todo.what == WEB_IMAGE_SAVE) boardStatusUploadDone();   // the last piece, or one that failed
}

void checkWebReminders() {
  ReminderList list;
  if (webTakeReminders(list)) {
    reminderFeature.setList(list);
    saveReminders();
  }
  WebReminderAction todo = webTakeReminderAction();
  if (todo.what == WEB_REMINDER_DISMISS) reminderFeature.dismiss(todo.id);
  if (todo.what == WEB_REMINDER_SNOOZE) reminderFeature.snooze(todo.id);
  if (todo.what == WEB_REMINDER_DISMISS_ALL) reminderFeature.dismissAll();
}

void checkWeb() {
  webUpdate();
  int zone = webTakeTimeZone();
  if (zone >= 0) {
    setTimeZone(zone);
    settings.putInt("zone", zone);
    Serial.printf("Time zone: %s\n", zoneLabels[zone]);
  }

  int index = webTakeFeature();
  if (index >= 0) startFeature(index);

  WebClock clockTodo = webTakeClock();
  int theme = webTakeTheme();
  ClockTheme *needs = nullptr;
  if (clockTodo == WEB_CLOCK_JUMP) needs = &marioTheme;
  if (clockTodo == WEB_CLOCK_COMET) needs = &spaceTheme;
  if (needs && themes[currentTheme] != needs) {
    for (int i = 0; i < THEME_COUNT; i++)
      if (themes[i] == needs) theme = i;
  }
  if (theme >= 0) {
    currentTheme = theme;
    clockFeature.setTheme(themes[theme]);
    Serial.printf("Clock theme: %s\n", themeLabels[theme]);
  }
  if ((theme >= 0 || clockTodo != WEB_CLOCK_NONE) && features[current] != &clockFeature) {
    for (int i = 0; i < FEATURE_COUNT; i++)
      if (features[i] == &clockFeature) startFeature(i);
  }
  if (clockTodo == WEB_CLOCK_NIGHT_ON || clockTodo == WEB_CLOCK_NIGHT_OFF) {
    marioTheme.setNightPreview(clockTodo == WEB_CLOCK_NIGHT_ON);
    spaceTheme.setNightPreview(clockTodo == WEB_CLOCK_NIGHT_ON);
  }
  if (clockTodo == WEB_CLOCK_JUMP) marioTheme.jump();
  if (clockTodo == WEB_CLOCK_COMET) spaceTheme.sendComet();

  checkWebTimer();
  if (webTakeNewGame()) {
    gameFeature.newGame();
    showFeature(&gameFeature);
  }
  checkWebText();
  checkWebReminders();
  checkWebImage();
  checkWebSlideshow();

  WebStopwatch todo = webTakeStopwatch();
  if (todo == WEB_STOPWATCH_NONE) return;
  showFeature(&stopwatchFeature);
  if (todo == WEB_STOPWATCH_TOGGLE) stopwatchFeature.startStop();
  if (todo == WEB_STOPWATCH_RESET) stopwatchFeature.reset();
}

// "set YYYY-MM-DD HH:MM:SS" (local time) sets the RTC
void checkSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  struct tm t = {};
  if (sscanf(line.c_str(), "set %d-%d-%d %d:%d:%d",
             &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) {
    Serial.println("Commands:  set YYYY-MM-DD HH:MM:SS");
    return;
  }
  t.tm_year -= 1900;   // struct tm counts years from 1900
  t.tm_mon -= 1;       // and months from 0
  t.tm_isdst = -1;     // let the time zone work out summer time
  Serial.println(rtcClock.setTime(t) ? "RTC: time set" : "RTC: not found");
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  boardStatusBegin();
  pinMode(BOOT_BUTTON, INPUT_PULLUP);

  setupPanel();
  if (const char *reason = boardStatusCrashLoop()) stopAfterCrashes(reason);
  settings.begin("matrix");
  setTimeZone(constrain(settings.getInt("zone", 0), 0, ZONE_COUNT - 1));   // local time for every clock source
  loadText();   // the text last sent from the web page
  loadReminders();
  if (!LittleFS.begin(true)) Serial.println("Images and GIFs: flash storage didn't start");
  for (ImageStore *store : {&imageStore, &gifStore})
    if (store->removeLeftover()) Serial.println("Images and GIFs: removed an upload that never finished");
  webSetStores(&imageStore, &gifStore);
  loadImages();
  setupWiFi();
  controllerBegin();   // the WiFi game controller
  ntpSync.begin(zoneRules[currentZone]);
  struct tm now;
  if (!rtcClock.begin()) Serial.println("RTC: not found (check its wiring)");
  else if (!rtcClock.getTime(now)) Serial.println("RTC: no time yet. Type  set YYYY-MM-DD HH:MM:SS  to set it.");

  startFeature(START_FEATURE);
  webBegin(modeLabels, MODE_COUNT, &current, themeLabels, THEME_COUNT, &currentTheme);
  webAddTimeZones(zoneLabels, ZONE_COUNT, &currentZone);
}

void loop() {
  boardStatusUpdate();
  checkBootButton();
  checkSerial();
  checkWiFi();
  controllerUpdate();
  checkWeb();
  ntpSync.update();
  checkUploadTimeout();
  if (!uploading) features[current]->update();
  checkAlerts();
  drawReminderDots();
}
