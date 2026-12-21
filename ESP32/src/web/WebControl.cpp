#include <WiFi.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include "WebControl.h"
#include "WebPage.h"
#include "../BoardStatus.h"
#include "../features/text/TextAssets.h"

#define WEB_NAME "smartmatrix"

static AsyncWebServer server(80);
struct ButtonList {
  const char *const *labels = nullptr;
  int count = 0;
  const int *current = nullptr;
  const std::atomic<int> *pending = nullptr;   // pressed on the page, not taken by loop() yet: -1 if none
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
struct MediaList {
  std::vector<String> names;
  String shown;
};
static MediaList media[2];   // WEB_IMAGE, WEB_GIF
static ImageStore *stores[2] = {nullptr, nullptr};
static WebImageAction imageAction;
static WebImageAction upload;   // the last piece taken, so the next one follows it
static WebSlideshow slideshows[2];   // WEB_IMAGE, WEB_GIF
static bool slideshowSent[2] = {false, false};
static const size_t UPLOAD_PIECE = 16384;

static const char *const DAY_LETTERS[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};

static String buttons(const ButtonList &list) {
  // A press loop() hasn't taken yet already counts, so the page shows it right away
  int on = list.pending && *list.pending >= 0 ? (int)*list.pending : list.current ? *list.current : -1;
  String html;
  for (int i = 0; i < list.count; i++) {
    html += "<button name=\"i\" value=\"" + String(i) + "\">" + list.labels[i] + "</button>";
    if (i == on) html += " &lt; on now";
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
// The time is a text box, not <input type="time">: that one shows AM/PM in many browsers.
static String reminderForm(int i) {
  bool adding = i == reminders.count;
  Reminder r = adding ? Reminder{"", 8, 0, 0, REMINDER_DEFAULT_COLOR} : reminders.items[i];
  char at[8];
  snprintf(at, sizeof(at), "%02d:%02d", r.hour, r.minute);
  String html = "<form action=\"/reminder\"><input type=\"hidden\" name=\"i\" value=\"" + String(i) + "\">\n" +
                "<input name=\"t\" maxlength=\"" + String(REMINDER_TEXT_CHARS) + "\" required placeholder=\"Take pills\" value=\"" +
                escaped(r.text) + "\"> <input name=\"at\" required size=\"5\" maxlength=\"5\" placeholder=\"HH:MM\" "
                "pattern=\"([01]?[0-9]|2[0-3]):[0-5][0-9]\" title=\"24-hour time, like 08:30 or 21:05\" value=\"" + at + "\"><br>\n";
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

// The HTTP status for the page: 200 taken, 409 no room, 413 too big, 503 busy (send it again), 400 anything else
static int takeImageAction(const WebImageAction &todo) {
  std::lock_guard<std::mutex> lock(imageLock);
  if (imageAction.what != WEB_IMAGE_NONE) return 503;
  if (!ImageStore::validName(todo.name)) return 400;
  MediaList &m = media[todo.kind];
  auto listed = std::find(m.names.begin(), m.names.end(), todo.name);
  if (todo.what == WEB_IMAGE_SAVE) {
    if (todo.at == 0 && listed == m.names.end() && m.names.size() >= ImageStore::MAX_IMAGES) return 409;
    bool follows = todo.at == 0 || (upload.kind == todo.kind && upload.name == todo.name && !upload.last &&
                                    upload.at + upload.len == todo.at);
    bool fits = todo.kind == WEB_GIF ? todo.at + todo.len <= ImageStore::GIF_BYTES : todo.len == ImageStore::BYTES && todo.last;
    if (!follows) return 400;
    if (!fits) return 413;
    if (todo.at == 0) boardStatusUploadStart();
    upload = todo;
    if (todo.last && listed == m.names.end()) m.names.push_back(todo.name);
  }
  if (todo.what == WEB_IMAGE_DELETE && listed != m.names.end()) m.names.erase(listed);
  if (todo.what != WEB_IMAGE_DELETE && todo.last) m.shown = todo.name;
  imageAction = todo;
  return 200;
}

static String imageList(WebMedia kind) {
  std::lock_guard<std::mutex> lock(imageLock);
  const MediaList &m = media[kind];
  String html;
  for (const String &name : m.names) {
    String n = escaped(name);
    html += "<button name=\"show\" value=\"" + n + "\">" + n + "</button> <button name=\"del\" value=\"" + n + "\">Delete</button>";
    if (stores[kind]) html += " " + String((stores[kind]->size(name) + 1023) / 1024) + " KB";
    if (name == m.shown) html += " &lt; on now";
    html += "<br>\n";
  }
  if (m.names.size() >= ImageStore::MAX_IMAGES) html += "<small>Delete one to add another.</small><br>\n";
  html += "<small>" + String((LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024) +
          " KB of storage left (images and GIFs share it)</small><br>\n";
  return html;
}

static String imageFull(WebMedia kind) {
  std::lock_guard<std::mutex> lock(imageLock);
  return media[kind].names.size() >= ImageStore::MAX_IMAGES ? " disabled" : "";
}

static String slideshowField(WebMedia kind, const String &name) {
  std::lock_guard<std::mutex> lock(imageLock);
  const WebSlideshow &show = slideshows[kind];
  if (name == "SLIDEON") return show.on ? " checked" : "";
  if (name == "SLIDESEC") return String(show.seconds);
  String html;
  for (const String &n : media[kind].names) {
    String e = escaped(n);
    html += "<label><input type=\"checkbox\" name=\"p\" value=\"" + e + "\"" +
            (show.picks.indexOf("/" + n + "/") >= 0 ? " checked" : "") + ">" + e + "</label> ";
  }
  return html.length() ? "In the slideshow: " + html + "<br>\n" : html;
}

// What the page shows when an upload piece isn't taken
static String uploadMessage(int status, const WebImageAction &todo) {
  if (status == 200 || status == 503) return String();
  if (status == 409) return "Not saved: 3 at most, delete one first";
  if (status == 413) return todo.kind == WEB_GIF ? "Not saved: the GIF is too big (" + String(ImageStore::GIF_BYTES / 1024) +
                                                   " KB at most)" : String("Not saved: the image isn't 64x64");
  if (status == 500) return "Upload failed: the board is low on memory (biggest free block " +
                            String(ESP.getMaxAllocHeap() / 1024) + " KB, each piece needs " + String(todo.len / 1024) + " KB)";
  return "Upload failed: a piece got lost on the way, or the name isn't allowed. Try again.";
}

// /image?show=cat  /image?del=cat  POST /image?name=cat&at=0 with the file as the body, in pieces, &more=1 on all but
// the last. /gif the same.
static void serveImages(const char *path, WebMedia kind) {
  server.on(path, HTTP_GET, [kind](AsyncWebServerRequest *request) {
    WebImageAction todo;
    todo.kind = kind;
    for (const char *what : {"show", "del"}) {
      if (!request->hasParam(what)) continue;
      todo.what = what[0] == 's' ? WEB_IMAGE_SHOW : WEB_IMAGE_DELETE;
      todo.name = request->getParam(what)->value();
      takeImageAction(todo);
    }
    request->redirect("/");
  });
  server.on(path, HTTP_POST,
    [kind](AsyncWebServerRequest *request) {
      WebImageAction todo;
      todo.what = WEB_IMAGE_SAVE;
      todo.kind = kind;
      todo.name = request->hasParam("name") ? request->getParam("name")->value() : String();
      todo.at = request->hasParam("at") ? request->getParam("at")->value().toInt() : 0;
      todo.len = request->contentLength();
      todo.last = !request->hasParam("more");
      todo.data = (uint8_t *)request->_tempObject;
      // no data: the piece was too big, or there was no memory to keep it
      int status = todo.data ? takeImageAction(todo) : todo.len > UPLOAD_PIECE ? 400 : 500;
      if (status == 200) request->_tempObject = nullptr;
      request->send(status, "text/plain", uploadMessage(status, todo));
    },
    nullptr,
    [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
      if (total > UPLOAD_PIECE || index + len > total) return;
      if (index == 0) request->_tempObject = malloc(total);
      if (request->_tempObject) memcpy((uint8_t *)request->_tempObject + index, data, len);
    });
}

// /slideshow?on=1&sec=5&p=cat&p=dog for the images, /gifslideshow the same for the GIFs
static void serveSlideshow(const char *path, WebMedia kind) {
  server.on(path, HTTP_GET, [kind](AsyncWebServerRequest *request) {
    if (request->hasParam("sec")) {
      std::lock_guard<std::mutex> lock(imageLock);
      WebSlideshow &show = slideshows[kind];
      show.on = request->hasParam("on");
      show.seconds = constrain(request->getParam("sec")->value().toInt(), 1, 600);
      show.picks = "/";
      for (size_t i = 0; i < request->params(); i++) {
        const AsyncWebParameter *p = request->getParam(i);
        if (p->name() == "p" && ImageStore::validName(p->value())) show.picks += p->value() + "/";
      }
      slideshowSent[kind] = true;
    }
    request->redirect("/");
  });
}

static String fillPage(const String &name) {
  if (name == "MODES") return buttons(features);
  if (name == "THEMES") return buttons(themes);
  if (name == "ZONES") return buttons(zones);
  if (name == "REMINDERS") return reminderForms();
  if (name == "IMAGES") return imageList(WEB_IMAGE);
  if (name == "IMAGEFULL") return imageFull(WEB_IMAGE);
  if (name == "GIFS") return imageList(WEB_GIF);
  if (name == "GIFFULL") return imageFull(WEB_GIF);
  if (name.startsWith("SLIDE")) return slideshowField(WEB_IMAGE, name);
  if (name.startsWith("GSLIDE")) return slideshowField(WEB_GIF, name.substring(1));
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
  features = {featureLabels, featureCount, currentFeature, &pendingFeature};
  themes = {themeLabels, themeCount, currentTheme, &pendingTheme};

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

  // The board's health for the page: uptime, why it started, memory, storage, the last problem
  // /status?clear=crash forgets the saved crash report
  server.on("/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("clear")) boardStatusClearCrash();
    request->send(200, "application/json", boardStatusJson());
  });

  serveImages("/image", WEB_IMAGE);
  serveImages("/gif", WEB_GIF);

  serveSlideshow("/slideshow", WEB_IMAGE);
  serveSlideshow("/gifslideshow", WEB_GIF);

  server.onNotFound([](AsyncWebServerRequest *request) { request->send(404, "text/plain", "Not found"); });
  server.begin();
  Serial.println("Web: server started on port 80");
}

void webAddTimeZones(const char *const *labels, int count, const int *current) {
  zones = {labels, count, current, &pendingZone};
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

void webSetImages(WebMedia kind, const std::vector<String> &names, const String &shown) {
  std::lock_guard<std::mutex> lock(imageLock);
  media[kind] = {names, shown};
}

WebImageAction webTakeImageAction() {
  std::lock_guard<std::mutex> lock(imageLock);
  WebImageAction todo = imageAction;
  imageAction = {};
  return todo;
}

void webSetStores(ImageStore *images, ImageStore *gifs) {
  std::lock_guard<std::mutex> lock(imageLock);
  stores[WEB_IMAGE] = images;
  stores[WEB_GIF] = gifs;
}

void webSetSlideshow(WebMedia kind, const WebSlideshow &newSlideshow) {
  std::lock_guard<std::mutex> lock(imageLock);
  slideshows[kind] = newSlideshow;
}

bool webTakeSlideshow(WebMedia kind, WebSlideshow &sent) {
  std::lock_guard<std::mutex> lock(imageLock);
  if (!slideshowSent[kind]) return false;
  slideshowSent[kind] = false;
  sent = slideshows[kind];
  return true;
}
