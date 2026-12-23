// Group 16 home security alarm (COE 381, project C3), ESP32.
// Everything that matters works without Wi-Fi. The rules are in alarm.h.

#include <Preferences.h>
#include "alarm.h"
#include "config.h"
#include "history.h"
#include "phone.h"

#if USE_RFID
#include <SPI.h>
#include <MFRC522.h>
MFRC522 rfid(RFID_SS_PIN, RFID_RST_PIN);
#endif

Alarm alarmSystem;
Shared shared;
Preferences store;
String typed;

// A contact must hold still for 40 ms before it counts.
struct Contact {
  uint8_t pin;
  bool open = false;
  bool last = false;
  uint32_t changed = 0;

  void begin() {
    pinMode(pin, INPUT_PULLUP);
    open = last = digitalRead(pin) == HIGH;
  }
  bool read(uint32_t now) {
    const bool raw = digitalRead(pin) == HIGH;
    if (raw != last) {
      last = raw;
      changed = now;
    }
    if (now - changed >= 40) open = last;
    return open;
  }
};

Contact door{DOOR_PIN};
Contact window{WINDOW_PIN};

Readings readSensors(uint32_t now) {
  // The PIRs give false readings while they settle after power-up.
  static bool warm = false;
  if (now >= PIR_WARMUP_MS) warm = true;
  Readings r;
  r.doorOpen = door.read(now);
  r.windowOpen = window.read(now);
  r.motion1 = warm && digitalRead(PIR1_PIN) == HIGH;
  r.motion2 = warm && digitalRead(PIR2_PIN) == HIGH;
  return r;
}

void record(uint32_t now, Event event, By by = By::Sensor) {
  if (event == Event::None) return;
  Serial.printf("%lu.%03lu s  %-11s  %s\n", (unsigned long)(now / 1000),
                (unsigned long)(now % 1000), name(alarmSystem.state()), name(event));
  // Flash wears out, so write only when the answer changes.
  const bool guarding = alarmSystem.guarding();
  if (store.getBool("armed", false) != guarding) store.putBool("armed", guarding);
  if (event == Event::StillLocked) return;      // the lockout is already listed
  Hold hold;
  shared.history.add(event, by, secondsUp());
  shared.changed = true;
}

// Keep the history through a power cut, writing at most every five seconds.
void saveHistory(uint32_t now) {
  static uint32_t savedAt = 0;
  if (now - savedAt < 5000) return;
  static History::Saved copy;
  {
    Hold hold;
    if (!shared.changed) return;
    shared.changed = false;
    copy = shared.history.save();
  }
  savedAt = now;
  store.putBytes("history", &copy, sizeof copy);
}

void loadHistory() {
  static History::Saved copy;
  if (store.getBytesLength("history") != sizeof copy) return;
  store.getBytes("history", &copy, sizeof copy);
  Hold hold;
  shared.history.load(copy);
}

// Tell the phone what's happening, and collect anything it asked for.
void sharePhone(uint32_t now, const Readings& r) {
  Ask ask;
  {
    Hold hold;
    shared.status = {alarmSystem.state(), r, alarmSystem.secondsLeft(now),
                     alarmSystem.sirenOn(), now >= PIR_WARMUP_MS};
    ask = shared.ask;
    shared.ask = Ask::Nothing;
    if (!shared.history.clockKnown() && clockSet()) {
      shared.history.clockFound(time(nullptr) - secondsUp());
      shared.changed = true;
    }
  }
  if (ask == Ask::Arm) record(now, alarmSystem.arm(now, r), By::Phone);
  if (ask == Ask::Disarm) record(now, alarmSystem.disarm(now), By::Phone);
}

void pressKey(char key, uint32_t now, const Readings& r) {
  if (key == '*') {
    typed = "";
  } else if (key == '#') {
    const bool right = sameText(typed, ALARM_PIN);
    typed = "";
    record(now, right ? alarmSystem.authorise(now, r) : alarmSystem.badCode(now), By::Keypad);
  } else if (isDigit(key) && typed.length() < 12) {
    typed += key;
  }
}

#if USE_KEYPAD
char readKeypad(uint32_t now) {
  static const char keys[4][4] = {"123", "456", "789", "*0#"};
  static uint32_t checked = 0;
  static char held = 0;
  if (now - checked < 25) return 0;
  checked = now;
  char found = 0;
  for (uint8_t row = 0; row < 4; row++) {
    pinMode(KEY_ROWS[row], OUTPUT);
    digitalWrite(KEY_ROWS[row], LOW);
    delayMicroseconds(5);
    for (uint8_t col = 0; col < 3; col++) {
      if (digitalRead(KEY_COLS[col]) == LOW) found = keys[row][col];
    }
    pinMode(KEY_ROWS[row], INPUT);
  }
  const char fresh = found != held ? found : 0;
  held = found;
  return fresh;
}
#endif

#if USE_RFID
void readCard(uint32_t now, const Readings& r) {
  static const char* const cards[] = ALARM_CARDS;
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;
  String id;
  for (byte i = 0; i < rfid.uid.size; i++) {
    char hex[3];
    snprintf(hex, sizeof hex, "%02X", rfid.uid.uidByte[i]);
    id += hex;
  }
  rfid.PICC_HaltA();
  bool known = false;
  for (const char* card : cards) known |= sameText(id, card);
  if (!known) Serial.println("Unknown card " + id);
  record(now, known ? alarmSystem.authorise(now, r) : alarmSystem.badCode(now), By::Card);
}
#endif

void showState(uint32_t now) {
  // Off, slow blink, on, fast blink, very fast blink.
  bool lit = false;
  switch (alarmSystem.state()) {
    case State::Disarmed: break;
    case State::ExitDelay: lit = now / 500 % 2; break;
    case State::Armed: lit = true; break;
    case State::EntryDelay: lit = now / 150 % 2; break;
    case State::Alarm: lit = now / 60 % 2; break;
  }
  digitalWrite(LED_PIN, lit);
}

void setup() {
  // The siren pin goes first, so a restart can't make it chirp.
  pinMode(SIREN_PIN, OUTPUT);
  digitalWrite(SIREN_PIN, LOW);
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(115200);
  door.begin();
  window.begin();
  pinMode(PIR1_PIN, INPUT_PULLDOWN);
  pinMode(PIR2_PIN, INPUT_PULLDOWN);
#if USE_KEYPAD
  for (uint8_t pin : KEY_COLS) pinMode(pin, INPUT_PULLUP);
  for (uint8_t pin : KEY_ROWS) pinMode(pin, INPUT);
#endif
#if USE_RFID
  SPI.begin();
  rfid.PCD_Init();
#endif
  store.begin("alarm", false);
  loadHistory();
  if (store.getBool("armed", false)) {
    alarmSystem.resumeArmed(millis());
    record(millis(), Event::Resumed, By::System);
  }
  Serial.printf("\nReady. %s\n", name(alarmSystem.state()));
  if (sameText(ALARM_PIN, "0000")) Serial.println("Still using the example PIN. Create secrets.h.");
#if USE_PHONE
  phone::begin();
#if USE_AWS
  cloud::begin();
#endif
#endif
}

void loop() {
  const uint32_t now = millis();
  const Readings r = readSensors(now);
#if BENCH_SERIAL
  while (Serial.available()) pressKey(Serial.read(), now, r);
#endif
#if USE_KEYPAD
  if (const char key = readKeypad(now)) pressKey(key, now, r);
#endif
#if USE_RFID
  readCard(now, r);
#endif
  record(now, alarmSystem.update(now, r));
  digitalWrite(SIREN_PIN, alarmSystem.sirenOn());
  sharePhone(now, r);
  saveHistory(now);
  showState(now);
  delay(2);
}
