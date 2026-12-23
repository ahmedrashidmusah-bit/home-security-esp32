#pragma once
// Example values only. Put your own in secrets.h, which Git ignores.
#define ALARM_PIN "0000"
// The IDs of enrolled cards, in capitals. Serial Monitor prints each new ID.
#define ALARM_CARDS { "00000000" }

// Phone app. Use letters and numbers, 10 or more. Don't reuse the door PIN.
#define APP_PASSWORD ""

// Your home Wi-Fi (2.4 GHz). Leave the name empty and the ESP32 makes its own
// "Home alarm" Wi-Fi instead, which is handy for a demo. Alerts need internet.
#define WIFI_NAME ""
#define WIFI_PASSWORD ""
#define HOTSPOT_PASSWORD ""

// Phone alerts. Make up a long random name and subscribe to it in the free ntfy
// app. Anyone who knows the name can read the alerts, so keep it secret.
#define ALERT_TOPIC ""

// Only for USE_AWS. The endpoint and the two files come from AWS IoT Core.
#define AWS_ENDPOINT ""
#define AWS_CERTIFICATE R"PEM(
paste the device certificate here
)PEM"
#define AWS_PRIVATE_KEY R"PEM(
paste the private key here
)PEM"
