#pragma once
// Optional: the alarm on AWS IoT Core by MQTT, so it can be used away from home.
//
//   home/alarm/status    ESP32 -> AWS   every change, and every 30 seconds
//   home/alarm/events    ESP32 -> AWS   one history entry at a time
//   home/alarm/command   AWS -> ESP32   "arm <time>", "disarm <time>" or "resend <time>"

#include <PubSubClient.h>

namespace cloud {

NetworkClientSecure secure;
PubSubClient mqtt(secure);
uint32_t sentId = 0;            // the newest history entry AWS has
bool sendNow = true;

void onCommand(char*, uint8_t* data, unsigned int length) {
  char text[40];
  if (length >= sizeof text) return;
  memcpy(text, data, length);
  text[length] = 0;
  char what[12];
  unsigned long sentAt;
  if (sscanf(text, "%11s %lu", what, &sentAt) != 2) return;
  // Refuse old commands, so a stored or repeated "disarm" can't be used later.
  if (!clockSet() || labs((long)(time(nullptr) - (time_t)sentAt)) > 30) return;
  if (!strcmp(what, "resend")) {
    sentId = 0;
    sendNow = true;
    return;
  }
  const Ask ask = !strcmp(what, "arm") ? Ask::Arm : !strcmp(what, "disarm") ? Ask::Disarm : Ask::Nothing;
  if (ask == Ask::Nothing) return;
  Hold hold;
  shared.ask = ask;             // the main loop checks it against the alarm's rules
}

void sendEvents() {
  History::Saved h;
  {
    Hold hold;
    if (!shared.history.clockKnown()) return;
    h = shared.history.save();
  }
  for (uint32_t i = 0; i < h.count; i++) {
    if (h.entries[i].id <= sentId) continue;
    if (!mqtt.publish("home/alarm/events", phone::entryJson(h.entries[i]).c_str())) return;
    sentId = h.entries[i].id;
  }
}

void sendStatus() {
  static String before;
  static uint32_t sentAt = 0;
  Status s;
  uint32_t last;
  {
    Hold hold;
    s = shared.status;
    last = shared.history.lastId();
  }
  const uint32_t left = s.secondsLeft;
  s.secondsLeft = 0;            // the countdown alone isn't worth a message
  const String now = phone::statusJson(s, last);
  if (!sendNow && now == before && millis() - sentAt < 30000) return;
  s.secondsLeft = left;
  if (!mqtt.publish("home/alarm/status", phone::statusJson(s, last).c_str())) return;
  before = now;
  sentAt = millis();
  sendNow = false;
}

void task(void*) {
  secure.setCACert(AWS_ROOT);
  secure.setCertificate(AWS_CERTIFICATE);
  secure.setPrivateKey(AWS_PRIVATE_KEY);
  mqtt.setServer(AWS_ENDPOINT, 8883);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(60);
  mqtt.setCallback(onCommand);
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (WiFi.status() != WL_CONNECTED) continue;
    if (!mqtt.connected()) {
      if (!mqtt.connect("home-alarm")) {
        Serial.printf("AWS not connected (%d). Trying again in 10 seconds.\n", mqtt.state());
        vTaskDelay(pdMS_TO_TICKS(10000));
        continue;
      }
      mqtt.subscribe("home/alarm/command");
      Serial.println("AWS connected.");
      sendNow = true;
    }
    mqtt.loop();
    sendEvents();
    sendStatus();
  }
}

void begin() {
  if (!strlen(AWS_ENDPOINT) || !strlen(WIFI_NAME)) {
    Serial.println("AWS is off: set WIFI_NAME and AWS_ENDPOINT in secrets.h.");
    return;
  }
  xTaskCreatePinnedToCore(task, "aws", 10240, nullptr, 1, nullptr, 0);
}

}  // namespace cloud
