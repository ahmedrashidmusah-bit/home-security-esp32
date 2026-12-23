// The smallest useful ESP32 -> AWS IoT Core program.
// Sends a number every 5 seconds and prints anything sent back.
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <PubSubClient.h>            // Library Manager: "PubSubClient" by Nick O'Leary
#if __has_include("secrets.h")
#include "secrets.h"                 // copy secrets.example.h to secrets.h first
#else
#include "secrets.example.h"
#endif

NetworkClientSecure secure;          // the encrypted connection
PubSubClient mqtt(secure);           // MQTT, spoken over that connection

void onMessage(char* topic, uint8_t* data, unsigned int length) {
  Serial.printf("%s says: %.*s\n", topic, (int)length, (const char*)data);
}

void setup() {
  Serial.begin(115200);
  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nWi-Fi connected.");

  secure.setCACert(AWS_ROOT_CA);           // proves this really is AWS
  secure.setCertificate(AWS_CERTIFICATE);  // proves to AWS who we are
  secure.setPrivateKey(AWS_PRIVATE_KEY);   // the secret half. Never share it
  mqtt.setServer(AWS_ENDPOINT, 8883);
  mqtt.setBufferSize(512);                 // the default 256 is easy to outgrow
  mqtt.setCallback(onMessage);
}

void loop() {
  if (!mqtt.connected()) {
    if (!mqtt.connect("hello-esp32")) {    // must match the client ID in the policy
      Serial.printf("Not connected (%d). Trying again.\n", mqtt.state());
      delay(5000);
      return;
    }
    Serial.println("AWS connected.");
    mqtt.subscribe("hello/down");
  }
  mqtt.loop();                             // receives messages and keeps us connected

  static uint32_t last = 0;
  if (millis() - last > 5000) {
    last = millis();
    char text[60];
    snprintf(text, sizeof text, "{\"seconds\":%lu}", (unsigned long)(millis() / 1000));
    Serial.println(mqtt.publish("hello/up", text) ? text : "Not sent.");
  }
}
