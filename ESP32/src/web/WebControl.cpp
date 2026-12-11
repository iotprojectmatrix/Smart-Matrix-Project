#include <WiFi.h>
#include <ESPmDNS.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <atomic>
#include "WebControl.h"
#include "WebPage.h"

#define WEB_NAME "smartmatrix"   // the page is at http://smartmatrix.local

static AsyncWebServer server(80);
struct ButtonList {
  const char *const *labels = nullptr;
  int count = 0;
  const int *current = nullptr;   // the one showing now, marked on the page
};
static ButtonList features, themes;

// Requests from the page, waiting for loop(). std::atomic: written by the server task, read by loop()
static std::atomic<int> pendingFeature(-1);
static std::atomic<int> pendingTheme(-1);
static std::atomic<int> pendingStopwatch(WEB_STOPWATCH_NONE);
static std::atomic<int> pendingClock(WEB_CLOCK_NONE);

// One button per entry, the one showing now marked
static String buttons(const ButtonList &list) {
  String html;
  for (int i = 0; i < list.count; i++) {
    html += "<button name=\"i\" value=\"" + String(i) + "\">" + list.labels[i] + "</button>";
    if (list.current && *list.current == i) html += " &lt; on now";
    html += "<br>\n";
  }
  return html;
}

// Fills the %...% placeholders in the page
static String fillPage(const String &name) {
  if (name == "MODES") return buttons(features);
  if (name == "THEMES") return buttons(themes);
  return String();
}

// Reads ?i=N into pending if it's a valid index, then goes back to the page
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

  // /feature?i=2 : switch to features[2].   /theme?i=1 : clock with themes[1]
  server.on("/feature", HTTP_GET, [](AsyncWebServerRequest *request) {
    takeIndex(request, features.count, pendingFeature);
  });
  server.on("/theme", HTTP_GET, [](AsyncWebServerRequest *request) {
    takeIndex(request, themes.count, pendingTheme);
  });

  // /stopwatch?do=toggle or /stopwatch?do=reset
  server.on("/stopwatch", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (request->hasParam("do")) {
      String what = request->getParam("do")->value();
      if (what == "toggle") pendingStopwatch = WEB_STOPWATCH_TOGGLE;
      if (what == "reset") pendingStopwatch = WEB_STOPWATCH_RESET;
    }
    request->redirect("/");
  });

  // /clock?do=night-on, night-off, jump or comet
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

  server.onNotFound([](AsyncWebServerRequest *request) { request->send(404, "text/plain", "Not found"); });
  server.begin();
  Serial.println("Web: server started on port 80");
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

int webTakeTheme() {
  return pendingTheme.exchange(-1);
}

WebClock webTakeClock() {
  return (WebClock)pendingClock.exchange(WEB_CLOCK_NONE);
}

WebStopwatch webTakeStopwatch() {
  return (WebStopwatch)pendingStopwatch.exchange(WEB_STOPWATCH_NONE);
}
