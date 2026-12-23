#pragma once
// The phone app: a page served by the ESP32 itself, plus alerts through ntfy.
//
// Two background tasks do this work, so slow Wi-Fi can never hold up the alarm.
// They share data with the main loop through Shared, always under its lock.

#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WebServer.h>
#include <WiFi.h>
#include <sys/time.h>
#include <time.h>
#include "alarm.h"
#include "config.h"
#include "history.h"
#include "phone_page.h"
#include "roots.h"

enum class Ask : uint8_t { Nothing, Arm, Disarm };

struct Status {
  State state = State::Disarmed;
  Readings sensors;
  uint32_t secondsLeft = 0;
  bool siren = false;
  bool motionReady = false;
};

struct Shared {
  SemaphoreHandle_t lock = xSemaphoreCreateMutex();
  Status status;
  Ask ask = Ask::Nothing;
  History history;
  bool changed = false;         // the history needs saving
};
extern Shared shared;

struct Hold {                   // locks here, unlocks when it goes out of scope
  Hold() { xSemaphoreTake(shared.lock, portMAX_DELAY); }
  ~Hold() { xSemaphoreGive(shared.lock); }
};

inline uint32_t secondsUp() { return esp_timer_get_time() / 1000000; }
inline bool clockSet() { return time(nullptr) > 1767225600; }   // after 1 Jan 2026

inline bool sameText(const String& a, const char* b) {
  // Takes the same time wherever the first wrong character is.
  uint8_t different = a.length() != strlen(b);
  for (size_t i = 0; i < a.length() && b[i]; i++) different |= a[i] ^ b[i];
  return different == 0;
}

namespace phone {

WebServer server(80);

// Wrong passwords are counted for each device, so one can't lock out the rest.
struct Visitor {
  uint32_t ip = 0;
  TryLimit tries{5, 60000};
};
Visitor visitors[6];

Visitor& visitor() {
  static uint8_t next = 0;
  const uint32_t ip = server.client().remoteIP();
  for (Visitor& v : visitors) if (v.ip == ip) return v;
  Visitor& v = visitors[next++ % 6];
  v = Visitor();
  v.ip = ip;
  return v;
}

bool allowed() {
  Visitor& v = visitor();
  const uint32_t now = millis();
  if (v.tries.locked(now)) {
    server.send(429, "text/plain", "Too many wrong passwords. Wait a minute.");
    return false;
  }
  if (sameText(server.header("X-App-Password"), APP_PASSWORD)) {
    v.tries.clear();
    return true;
  }
  if (v.tries.fail(now)) {
    // At most one alert every ten minutes, however long someone keeps trying.
    static bool told = false;
    static uint32_t toldAt = 0;
    if (!told || now - toldAt > 600000) {
      told = true;
      toldAt = now;
      Hold hold;
      shared.history.add(Event::PhoneLocked, By::Phone, secondsUp());
      shared.changed = true;
    }
  }
  server.send(401, "text/plain", "Wrong password.");
  return false;
}

// Without internet, the phone's own clock is used for the history.
void takeClock() {
  if (clockSet()) return;
  const time_t given = strtoul(server.header("X-Phone-Time").c_str(), nullptr, 10);
  if (given < 1767225600 || given > 4102444800) return;
  const timeval now = {given, 0};
  settimeofday(&now, nullptr);
}

const char* word(State s) {
  switch (s) {
    case State::Disarmed: return "off";
    case State::ExitDelay: return "leaving";
    case State::Armed: return "armed";
    case State::EntryDelay: return "entry";
    case State::Alarm: return "alarm";
  }
  return "off";
}

// The page and the AWS option send exactly the same JSON.
String statusJson(const Status& s, uint32_t last) {
  char out[240];
  snprintf(out, sizeof out,
           "{\"state\":\"%s\",\"left\":%lu,\"door\":%d,\"window\":%d,\"living\":%d,"
           "\"bedroom\":%d,\"motionReady\":%d,\"siren\":%d,\"last\":%lu}",
           word(s.state), (unsigned long)s.secondsLeft, s.sensors.doorOpen,
           s.sensors.windowOpen, s.sensors.motion1, s.sensors.motion2, s.motionReady,
           s.siren, (unsigned long)last);
  return out;
}

String entryJson(const Entry& e) {
  static const char* const clocks[] = {"start", "real", "lost"};
  char out[180];
  snprintf(out, sizeof out,
           "{\"id\":%lu,\"t\":%lu,\"clock\":\"%s\",\"what\":\"%s\",\"by\":\"%s\",\"bad\":%d}",
           (unsigned long)e.id, (unsigned long)e.seconds, clocks[uint8_t(e.clock)],
           name(e.event), name(e.by), needsAlert(e.event));
  return out;
}

void sendStatus() {
  if (!allowed()) return;
  takeClock();
  Status s;
  uint32_t last;
  {
    Hold hold;
    s = shared.status;
    last = shared.history.lastId();
  }
  server.send(200, "application/json", statusJson(s, last));
}

void sendHistory() {
  if (!allowed()) return;
  History::Saved h;
  {
    Hold hold;
    h = shared.history.save();
  }
  String out = "[";
  out.reserve(h.count * 130 + 2);
  for (int i = h.count - 1; i >= 0; i--) {      // newest first
    out += entryJson(h.entries[i]);
    if (i) out += ",";
  }
  server.send(200, "application/json", out + "]");
}

void take(Ask ask) {
  if (!allowed()) return;
  {
    Hold hold;
    shared.ask = ask;           // the main loop checks it against the alarm's rules
  }
  server.send(202, "text/plain", "Sent.");
}

void webTask(void*) {
  static const char* wanted[] = {"X-App-Password", "X-Phone-Time"};
  server.collectHeaders(wanted, 2);
  server.on("/", HTTP_GET, [] {
    server.sendHeader("Content-Security-Policy",
                      "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
                      "connect-src 'self'; img-src data:; frame-ancestors 'none'");
    server.send_P(200, "text/html; charset=utf-8", PHONE_PAGE);
  });
  server.on("/api/status", HTTP_GET, sendStatus);
  server.on("/api/history", HTTP_GET, sendHistory);
  server.on("/api/arm", HTTP_POST, [] { take(Ask::Arm); });
  server.on("/api/disarm", HTTP_POST, [] { take(Ask::Disarm); });
  server.onNotFound([] { server.send(404, "text/plain", "Not found."); });
  server.begin();

  const bool hotspot = !strlen(WIFI_NAME);
  bool online = false;
  uint32_t triedAt = millis();
  for (;;) {
    server.handleClient();
    if (!hotspot) {
      const bool connected = WiFi.status() == WL_CONNECTED;
      if (connected && !online) {
        MDNS.end();
        MDNS.begin("alarm");
        Serial.printf("Phone app: http://%s or http://alarm.local\n",
                      WiFi.localIP().toString().c_str());
      }
      if (connected) triedAt = millis();
      if (!connected && millis() - triedAt > 30000) {
        triedAt = millis();
        WiFi.reconnect();
      }
      online = connected;
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

bool sendAlert(const Entry& e) {
  char text[120];
  char when[8] = "";
  if (e.clock == Clock::Real) {
    const time_t t = e.seconds;
    tm parts;
    gmtime_r(&t, &parts);       // Ghana uses GMT all year
    strftime(when, sizeof when, "%H:%M", &parts);
  }
  snprintf(text, sizeof text, "%s%s%s", name(e.event), *when ? " at " : "", when);

  NetworkClientSecure secure;
  secure.setCACert(ALERT_ROOTS);
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  if (!http.begin(secure, String("https://ntfy.sh/") + ALERT_TOPIC)) return false;
  http.addHeader("Title", "Home alarm");
  http.addHeader("Priority", isIntrusion(e.event) ? "urgent" : "high");
  http.addHeader("Tags", isIntrusion(e.event) ? "rotating_light" : "warning");
  const int code = http.POST(String(text));
  http.end();
  if (code != 200) Serial.printf("Alert not sent (%d). It will try again.\n", code);
  return code == 200;
}

void alertTask(void*) {
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(500));
    if (WiFi.status() != WL_CONNECTED) continue;
    Entry e;
    bool any;
    {
      Hold hold;
      any = shared.history.nextAlert(e);
    }
    if (!any) continue;
    if (sendAlert(e)) {
      Hold hold;
      shared.history.markSent(e.id);
      shared.changed = true;
    } else {
      vTaskDelay(pdMS_TO_TICKS(15000));
    }
  }
}

void begin() {
  if (strlen(APP_PASSWORD) < 10) {
    Serial.println("Phone app is off: choose an APP_PASSWORD of 10 or more characters in secrets.h.");
    return;
  }
  if (strlen(WIFI_NAME)) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("alarm");
    WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
    configTime(0, 0, "pool.ntp.org");
  } else if (strlen(HOTSPOT_PASSWORD) >= 10) {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("Home alarm", HOTSPOT_PASSWORD);
    Serial.println("Phone app: join the \"Home alarm\" Wi-Fi, then open http://192.168.4.1");
  } else {
    Serial.println("Phone app is off: set WIFI_NAME, or a HOTSPOT_PASSWORD of 10 or more characters.");
    return;
  }
  // Core 0 runs the Wi-Fi. The alarm itself runs on core 1.
  xTaskCreatePinnedToCore(webTask, "web", 8192, nullptr, 1, nullptr, 0);
  if (strlen(ALERT_TOPIC) >= 16) {
    xTaskCreatePinnedToCore(alertTask, "alerts", 10240, nullptr, 1, nullptr, 0);
  } else {
    Serial.println("Phone alerts are off: set an ALERT_TOPIC of 16 or more characters.");
  }
}

}  // namespace phone

#if USE_AWS
#include "cloud.h"
#endif
