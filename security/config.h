#pragma once
#include <stdint.h>

// Copy secrets.example.h to secrets.h and choose your own PIN there.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

// Set these to 1 as each part arrives.
#define USE_KEYPAD 0
#define USE_RFID 0            // also needs the "MFRC522" library
#define USE_PHONE 1           // the phone app. Fill in secrets.h first.
#define USE_AWS 0             // control from anywhere. Needs the PubSubClient library.
#define BENCH_SERIAL 1        // type the PIN in Serial Monitor. Set to 0 for the demo.

// Reed switches close when the magnet is near. A cut wire reads as open.
constexpr uint8_t DOOR_PIN = 32;
constexpr uint8_t WINDOW_PIN = 33;

// HC-SR501: 5 V supply, about 3.3 V output.
constexpr uint8_t PIR1_PIN = 25;
constexpr uint8_t PIR2_PIN = 26;
constexpr uint32_t PIR_WARMUP_MS = 60000;

// Drives the relay's transistor. Never wire a relay coil or siren to a pin.
constexpr uint8_t SIREN_PIN = 27;
constexpr uint8_t LED_PIN = 2;

// RC522: 3.3 V only. SCK 18, MISO 19, MOSI 23.
constexpr uint8_t RFID_SS_PIN = 21;
constexpr uint8_t RFID_RST_PIN = 22;

// 4x4 keypad. The letter column stays unconnected.
constexpr uint8_t KEY_ROWS[4] = {13, 14, 16, 17};
constexpr uint8_t KEY_COLS[3] = {4, 5, 15};
