#include <WiFi.h>
#include <ESPmDNS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include "WebControl.h"
#include "WebPage.h"
#include "../features/text/TextAssets.h"

#define WEB_NAME "smartmatrix"

static AsyncWebServer server(80);
struct ButtonList {
  const char *const *labels = nullptr;
  int count = 0;
  const int *current = nullptr;
};
static ButtonList features, themes, zones;

// Written by the server task, read by loop()
static std::atomic<int> pendingFeature(-1);
static std::atomic<int> pendingTheme(-1);
static std::atomic<int> pendingZone(-1);
static std::atomic<int> pendingStopwatch(WEB_STOPWATCH_NONE);
static std::atomic<int> pendingClock(WEB_CLOCK_NONE);
static std::atomic<int> pendingTimer(WEB_TIMER_NONE);
static std::atomic<int> pendingTimerSeconds(-1);

// The text form: the server task writes it, loop() reads it, so the lock keeps them apart
static std::mutex textLock;
static WebText text;            // what the form shows
static bool textSent = false;   // sent from the page, and loop() hasn't taken it yet

// The reminders: kept apart the same way
static std::mutex reminderLock;
static ReminderList reminders = {};
static bool remindersChanged = false;
static ReminderAlert alerts[REMINDER_MAX];
static int alertCount = 0;
static WebReminderAction reminderAction;
static std::mutex imageLock;
static std::vector<String> imageNames;
static String image;
static WebImageAction imageAction;

static const char *const DAY_LETTERS[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};

static String buttons(const ButtonList &list) {
  String html;
  for (int i = 0; i < list.count; i++) {
    html += "<button name=\"i\" value=\"" + String(i) + "\">" + list.labels[i] + "</button>";
    if (list.current && *list.current == i) html += " &lt; on now";
    html += "<br>\n";
  }
  return html;
}

// The typed text, safe inside <textarea>. % too: the page filler would take it for a %NAME%
static String escaped(const String &typed) {
  String html;
  for (char c : typed) {
    if (c == '&') html += "&amp;";
    else if (c == '<') html += "&lt;";
    else if (c == '>') html += "&gt;";
    else if (c == '%') html += "&#37;";
    else if (c == '"') html += "&quot;";
    else html += c;
  }
  return html;
}

static String radio(const char *name, int value, bool checked, const String &label) {
  return "<label style=\"white-space:nowrap\"><input type=\"radio\" name=\"" + String(name) + "\" value=\"" + String(value) + "\"" +
         (checked ? " checked" : "") + ">" + label + "</label>\n";
}

static String textColors() {
  String html;
  for (int i = 0; i < TEXT_COLOR_COUNT; i++) {
    const TextColor &c = TEXT_COLORS[i];
    String swatch = i == TEXT_RAINBOW ? "linear-gradient(90deg,red,yellow,lime,cyan,blue,magenta)"
                                      : "rgb(" + String(c.r) + "," + String(c.g) + "," + String(c.b) + ")";
    html += radio("c", i, i == text.color,
                  "<span style=\"background:" + swatch + ";border:1px solid gray\">&nbsp;&nbsp;&nbsp;</span>&nbsp;" + c.name);
  }
  return html;
}

static String textSpeeds() {
  String html;
  for (int i = 0; i < TEXT_SPEED_COUNT; i++) html += radio("s", i, i == text.speed, TEXT_SPEEDS[i].name);
  return html;
}

// One form for reminder i. i == count: an empty one, to add a reminder.
static String reminderForm(int i) {
  bool adding = i == reminders.count;
  Reminder r = adding ? Reminder{"", 8, 0, 0, REMINDER_DEFAULT_COLOR} : reminders.items[i];
  char at[8];
  snprintf(at, sizeof(at), "%02d:%02d", r.hour, r.minute);
  String html = "<form action=\"/reminder\"><input type=\"hidden\" name=\"i\" value=\"" + String(i) + "\">\n" +
                "<input name=\"t\" maxlength=\"" + String(REMINDER_TEXT_CHARS) + "\" required placeholder=\"Take pills\" value=\"" +
                escaped(r.text) + "\"> <input type=\"time\" name=\"at\" required value=\"" + at + "\"><br>\n";
  for (int d = 0; d < 7; d++)
    html += "<label><input type=\"checkbox\" name=\"d" + String(d) + "\"" + (r.days >> d & 1 ? " checked" : "") + ">" +
            DAY_LETTERS[d] + "</label>";
  html += "<br>\n<select name=\"c\">";
  for (int c = 0; c < TEXT_RAINBOW; c++)
    html += "<option value=\"" + String(c) + "\"" + (c == r.color ? " selected" : "") + ">" + TEXT_COLORS[c].name + "</option>";
  html += "</select>\n";
  html += adding ? "<button>Add</button>" : "<button>Save</button> <button name=\"del\" value=\"1\">Delete</button>";
  return html + "</form><br>\n";
}

// One line per ringing, missed or snoozed reminder, with its own buttons
static String reminderAlert(const ReminderAlert &a) {
  const TextColor &c = TEXT_COLORS[a.reminder.color];
  char line[64];
  if (a.state == REMINDER_SNOOZED) snprintf(line, sizeof(line), "snoozed until %02d:%02d", a.untilHour, a.untilMinute);
  else snprintf(line, sizeof(line), "%02d:%02d, %s", a.reminder.hour, a.reminder.minute,
                a.state == REMINDER_RINGING ? "ringing now" : "missed");
  String html = "<form action=\"/reminder\"><input type=\"hidden\" name=\"id\" value=\"" + String(a.id) + "\">" +
                "<span style=\"color:rgb(" + String(c.r) + "," + String(c.g) + "," + String(c.b) + ")\">&#9679;</span> <b>" +
                escaped(a.reminder.text) + "</b> " + line + " <button name=\"do\" value=\"dismiss\">Dismiss</button>";
  if (a.state != REMINDER_SNOOZED) html += " <button name=\"do\" value=\"snooze\">Snooze 5 min</button>";
  return html + "</form>\n";
}

static String reminderForms() {
  std::lock_guard<std::mutex> lock(reminderLock);
  String html;
  for (int i = 0; i < alertCount; i++) html += reminderAlert(alerts[i]);
  if (alertCount > 1) html += "<form action=\"/reminder\"><button name=\"do\" value=\"dismiss-all\">Dismiss all</button></form>\n";
  if (alertCount > 0) html += "<br>\n";
  for (int i = 0; i < reminders.count; i++) html += reminderForm(i);
  if (reminders.count < REMINDER_MAX) html += reminderForm(reminders.count);
  return html;
}

// i = count adds one. No day ticked: it rings once.
static void editReminder(AsyncWebServerRequest *request) {
  std::lock_guard<std::mutex> lock(reminderLock);
  int i = request->getParam("i")->value().toInt();
  if (i < 0 || i > reminders.count || i == REMINDER_MAX) return;
  if (request->hasParam("del")) {
    if (i == reminders.count) return;
    reminders.count--;
    memmove(&reminders.items[i], &reminders.items[i + 1], (reminders.count - i) * sizeof(Reminder));
    remindersChanged = true;
    return;
  }

  Reminder r = {};
  int hour, minute;
  String typed = request->hasParam("t") ? request->getParam("t")->value() : String();
  typed.trim();
  if (typed.length() == 0 || !request->hasParam("at") ||
      sscanf(request->getParam("at")->value().c_str(), "%d:%d", &hour, &minute) != 2) return;
  strlcpy(r.text, typed.c_str(), sizeof(r.text));
  r.hour = constrain(hour, 0, 23);
  r.minute = constrain(minute, 0, 59);
  for (int d = 0; d < 7; d++)
    if (request->hasParam("d" + String(d))) r.days |= 1 << d;
  if (request->hasParam("c")) r.color = constrain(request->getParam("c")->value().toInt(), 0, TEXT_RAINBOW - 1);
  reminders.items[i] = r;
  if (i == reminders.count) reminders.count++;
  remindersChanged = true;
}

static bool takeImageAction(WebImage what, const String &name, uint8_t *pixels = nullptr) {
  std::lock_guard<std::mutex> lock(imageLock);
  if (imageAction.what != WEB_IMAGE_NONE || !ImageStore::validName(name)) return false;
  auto listed = std::find(imageNames.begin(), imageNames.end(), name);
  if (what == WEB_IMAGE_DELETE && listed != imageNames.end()) imageNames.erase(listed);
  if (what == WEB_IMAGE_SAVE && listed == imageNames.end()) {
    if (imageNames.size() >= ImageStore::MAX_IMAGES) return false;
    imageNames.push_back(name);
  }
  if (what != WEB_IMAGE_DELETE) image = name;
  imageAction = {what, name, pixels};
  return true;
}

static String imageList() {
  std::lock_guard<std::mutex> lock(imageLock);
  String html;
  for (const String &name : imageNames) {
    String n = escaped(name);
    html += "<button name=\"show\" value=\"" + n + "\">" + n + "</button> <button name=\"del\" value=\"" + n + "\">Delete</button>";
    if (name == image) html += " &lt; on now";
    html += "<br>\n";
  }
  if (imageNames.size() >= ImageStore::MAX_IMAGES) html += "<small>Delete one to add another.</small><br>\n";
  return html;
}

static String fillPage(const String &name) {
  if (name == "MODES") return buttons(features);
  if (name == "THEMES") return buttons(themes);
  if (name == "ZONES") return buttons(zones);
  if (name == "REMINDERS") return reminderForms();
  if (name == "IMAGES") return imageList();
  if (name == "IMAGEFULL") {
    std::lock_guard<std::mutex> lock(imageLock);
    return imageNames.size() >= ImageStore::MAX_IMAGES ? " disabled" : "";
  }
  std::lock_guard<std::mutex> lock(textLock);
  if (name == "TEXT") return escaped(text.text);
  if (name == "TEXTCOLORS") return textColors();
  if (name == "TEXTSPEEDS") return textSpeeds();
  if (name == "TEXTSCROLL") return text.scroll ? " checked" : "";
  return String();
}

static void takeIndex(AsyncWebServerRequest *request, int count, std::atomic<int> &pending) {
  if (request->hasParam("i")) {
    int i = request->getParam("i")->value().toInt();
    if (i >= 0 && i < count) pending = i;
  }
  request->redirect("/");
}

void webBegin(const char *const *featureLabels, int featureCount, const int *currentFeature,
              const char *const *themeLabels, int themeCount, const int *currentTheme) {
  features = {featureLabels, featureCount, currentFeature};
  themes = {themeLabels, themeCount, currentTheme};

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send(200, "text/html", WEB_PAGE, fillPage);
  });

  server.on("/feature", HTTP_GET, [](AsyncWebServerRequest *request) {
    takeIndex(request, features.count, pendingFeature);
  });
  server.on("/theme", HTTP_GET, [](AsyncWebServerRequest *request) {
    takeIndex(request, themes.count, pendingTheme);
  });
  server.on("/timezone", HTTP_GET, [](AsyncWebServerRequest *request) {
    takeIndex(request, zones.count, pendingZone);
  });

  server.on("/stopwatch", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("do")) {
      String what = request->getParam("do")->value();
      if (what == "toggle") pendingStopwatch = WEB_STOPWATCH_TOGGLE;
      if (what == "reset") pendingStopwatch = WEB_STOPWATCH_RESET;
    }
    request->redirect("/");
  });

  server.on("/clock", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("do")) {
      String what = request->getParam("do")->value();
      if (what == "night-on") pendingClock = WEB_CLOCK_NIGHT_ON;
      if (what == "night-off") pendingClock = WEB_CLOCK_NIGHT_OFF;
      if (what == "jump") pendingClock = WEB_CLOCK_JUMP;
      if (what == "comet") pendingClock = WEB_CLOCK_COMET;
    }
    request->redirect("/");
  });

  // /timer?do=toggle|reset   /timer?sec=N (presets)   /timer?h=H&min=M (the boxes)
  server.on("/timer", HTTP_GET, [](AsyncWebServerRequest *request) {
    int seconds = -1;
    if (request->hasParam("sec")) seconds = request->getParam("sec")->value().toInt();
    else if (request->hasParam("min")) {
      long hours = request->hasParam("h") ? request->getParam("h")->value().toInt() : 0;
      long minutes = request->getParam("min")->value().toInt();
      if (hours >= 0 && hours <= 9 && minutes >= 0 && minutes <= 599) seconds = (hours * 60 + minutes) * 60;
    }
    if (seconds > 0) pendingTimerSeconds = seconds;   // 0 or junk: ignored
    if (request->hasParam("do")) {
      String what = request->getParam("do")->value();
      if (what == "toggle") pendingTimer = WEB_TIMER_TOGGLE;
      if (what == "reset") pendingTimer = WEB_TIMER_RESET;
    }
    request->redirect("/");
  });

  // /text?t=Hello&c=0&s=1&scroll=1 (the text form). Empty text keeps the text there is.
  server.on("/text", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("t")) {
      std::lock_guard<std::mutex> lock(textLock);
      String typed = request->getParam("t")->value();
      typed.trim();
      if (typed.length() > 0) text.text = typed.substring(0, 4 * TEXT_MAX_CHARS);   // UTF-8: up to 4 bytes a character
      if (request->hasParam("c")) text.color = constrain(request->getParam("c")->value().toInt(), 0, TEXT_COLOR_COUNT - 1);
      if (request->hasParam("s")) text.speed = constrain(request->getParam("s")->value().toInt(), 0, TEXT_SPEED_COUNT - 1);
      text.scroll = request->hasParam("scroll");
      textSent = true;
    }
    request->redirect("/");
  });

  // /reminder?i=N&t=Take+pills&at=08:00&d1=on&c=5 saves reminder N, &del=1 deletes it.
  // /reminder?do=dismiss|snooze&id=N for one that rang, /reminder?do=dismiss-all
  server.on("/reminder", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("do")) {
      std::lock_guard<std::mutex> lock(reminderLock);
      String what = request->getParam("do")->value();
      reminderAction.id = request->hasParam("id") ? request->getParam("id")->value().toInt() : 0;
      if (what == "dismiss") reminderAction.what = WEB_REMINDER_DISMISS;
      if (what == "snooze") reminderAction.what = WEB_REMINDER_SNOOZE;
      if (what == "dismiss-all") reminderAction.what = WEB_REMINDER_DISMISS_ALL;
    } else if (request->hasParam("i")) {
      editReminder(request);
    }
    request->redirect("/");
  });

  // /image?show=cat  /image?del=cat  POST /image?name=cat with the 64x64 RGB565 pixels as the body
  server.on("/image", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("show")) takeImageAction(WEB_IMAGE_SHOW, request->getParam("show")->value());
    if (request->hasParam("del")) takeImageAction(WEB_IMAGE_DELETE, request->getParam("del")->value());
    request->redirect("/");
  });
  server.on("/image", HTTP_POST,
    [](AsyncWebServerRequest *request) {
      String name = request->hasParam("name") ? request->getParam("name")->value() : String();
      if (!request->_tempObject) {
        request->send(400, "text/plain", "Not a 64x64 image");
      } else if (!takeImageAction(WEB_IMAGE_SAVE, name, (uint8_t *)request->_tempObject)) {
        request->send(409, "text/plain", "Not saved: 3 images at most, delete one first");
      } else {
        request->_tempObject = nullptr;
        request->send(200);
      }
    },
    nullptr,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      if (total != ImageStore::BYTES || index + len > total) return;
      if (index == 0) request->_tempObject = malloc(total);
      if (request->_tempObject) memcpy((uint8_t *)request->_tempObject + index, data, len);
    });

  server.onNotFound([](AsyncWebServerRequest *request) { request->send(404, "text/plain", "Not found"); });
  server.begin();
  Serial.println("Web: server started on port 80");
}

void webAddTimeZones(const char *const *labels, int count, const int *current) {
  zones = {labels, count, current};
}

void webUpdate() {
  static bool started = false;
  if (started || WiFi.status() != WL_CONNECTED) return;
  started = true;
  if (MDNS.begin(WEB_NAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("Web: open http://%s.local or http://%s\n", WEB_NAME, WiFi.localIP().toString().c_str());
  } else {
    Serial.printf("Web: open http://%s\n", WiFi.localIP().toString().c_str());
  }
}

int webTakeFeature() {
  return pendingFeature.exchange(-1);
}

int webTakeTimeZone() {
  return pendingZone.exchange(-1);
}

int webTakeTheme() {
  return pendingTheme.exchange(-1);
}

WebClock webTakeClock() {
  return (WebClock)pendingClock.exchange(WEB_CLOCK_NONE);
}

WebTimer webTakeTimer() {
  return (WebTimer)pendingTimer.exchange(WEB_TIMER_NONE);
}

int webTakeTimerSeconds() {
  return pendingTimerSeconds.exchange(-1);
}

WebStopwatch webTakeStopwatch() {
  return (WebStopwatch)pendingStopwatch.exchange(WEB_STOPWATCH_NONE);
}

void webSetText(const WebText &newText) {
  std::lock_guard<std::mutex> lock(textLock);
  text = newText;
}

bool webTakeText(WebText &sent) {
  std::lock_guard<std::mutex> lock(textLock);
  if (!textSent) return false;
  textSent = false;
  sent = text;
  return true;
}

void webSetReminders(const ReminderList &list) {
  std::lock_guard<std::mutex> lock(reminderLock);
  reminders = list;
}

bool webTakeReminders(ReminderList &list) {
  std::lock_guard<std::mutex> lock(reminderLock);
  if (!remindersChanged) return false;
  remindersChanged = false;
  list = reminders;
  return true;
}

void webSetReminderAlerts(const ReminderAlert *list, int count) {
  std::lock_guard<std::mutex> lock(reminderLock);
  memcpy(alerts, list, count * sizeof(ReminderAlert));
  alertCount = count;
}

WebReminderAction webTakeReminderAction() {
  std::lock_guard<std::mutex> lock(reminderLock);
  WebReminderAction todo = reminderAction;
  reminderAction = {};
  return todo;
}

void webSetImages(const std::vector<String> &names, const String &shown) {
  std::lock_guard<std::mutex> lock(imageLock);
  imageNames = names;
  image = shown;
}

WebImageAction webTakeImageAction() {
  std::lock_guard<std::mutex> lock(imageLock);
  WebImageAction todo = imageAction;
  imageAction = {};
  return todo;
}
