# Home security and intrusion alarm

COE 381, project C3, Group 16. This is starter code for the ESP32.

**Tested so far:** the alarm rules pass 49 checks, and the sketch compiles for the ESP32 with and without the keypad. **Not tested:** any real sensor, relay, siren, card reader or keypad. The card reader code hasn't been compiled yet, because it needs a library that isn't installed.

## Settle this first

The brief asks for a **keypad PIN**. The group's report proposes RFID cards instead. Ask the lecturer in writing now. The code supports both, so the safe choice is to build the keypad and add RFID as an extra.

## Try it today, with only the ESP32 and jumper wires

1. Open `security/security.ino` in the Arduino IDE. Choose **ESP32 Dev Module**.
2. Copy `secrets.example.h` to `secrets.h` and choose your own PIN.
3. Join GPIO 32 to GND and GPIO 33 to GND with jumper wires. Each wire stands in for a closed door or window.
4. Upload, then open Serial Monitor at 115200.
5. Type your PIN, then `#`, and press Enter. Wait 30 seconds until it says **Armed**.
6. Pull out the GPIO 32 wire (the door). You have 15 seconds to type the PIN. Pull out GPIO 33 (the window) and it alarms at once.

Leave the two motion pins empty for now. The code holds them at "no movement".

## Wiring

| Part | ESP32 pin | Notes |
|---|---|---|
| Door reed switch | GPIO 32 and GND | A cut wire counts as an open door |
| Window reed switch | GPIO 33 and GND | Alarms at once |
| Motion sensor 1, 2 | GPIO 25, 26 | Powered from 5 V. Measure the output first: it must be about 3.3 V |
| Siren driver | GPIO 27 | To the transistor's base through a resistor. Add 10 kΩ from GPIO 27 to GND |
| RC522 card reader | SCK 18, MISO 19, MOSI 23, SS 21, RST 22 | **3.3 V only.** 5 V can destroy it |
| Keypad rows 1 to 4 | GPIO 13, 14, 16, 17 | |
| Keypad columns 1 to 3 | GPIO 4, 5, 15 | Leave the letter column unconnected |

**Siren circuit.** The 12 V supply feeds the relay coil. The transistor switches the coil's ground side, with a diode across the coil, its stripe to +12 V. Join the 12 V supply's ground to the ESP32's ground. Never connect 12 V to the ESP32. Check that the siren draws less than the 1 A adapter can give. Do this step with someone who has wired a relay before, and test it with an LED before the siren.

On some boards (ESP32-WROVER), GPIO 16 and 17 are already used. Choose two other pins in `config.h` if that's yours.

## How it behaves

| State | What happens |
|---|---|
| Disarmed | Sensors are ignored |
| Exit delay | 30 seconds to leave |
| Armed | Door starts the entry delay. Window or movement alarms at once |
| Entry delay | 15 seconds to enter the PIN. Movement is ignored, because you must walk to the keypad |
| Alarm | Siren for 3 minutes, then it rests. The alarm stays on until someone resets it |

It won't arm with the window open. Five wrong tries lock it for a minute, but never silence the siren. If power fails while it's armed, it comes back armed.

## Build order

| Step | Done when |
|---|---|
| 1. Jumper wire test above | All five states appear in Serial Monitor |
| 2. Reed switches | 20 openings, 20 detections, no false ones in an hour |
| 3. Motion sensors | Works after a one-minute warm-up. Note the range and false alarms |
| 4. Relay with an LED, then the siren | Siren stays silent through ten restarts |
| 5. Keypad, then cards | Set `USE_KEYPAD`, then `USE_RFID`, to 1 in `config.h`. Set `BENCH_SERIAL` to 0 |
| 6. Phone alerts, history and remote control | Unplug the router: the local alarm must still work |

Steps 1 to 5 are the alarm. **Step 6 isn't written yet**, and the brief asks for it. It needs the group to choose Blynk or MQTT first. Event history currently goes only to Serial Monitor.

## For the report

Fill these in from real tests. Don't estimate them.

| Test | Runs | Passed | Average time |
|---|---|---|---|
| Door opened, siren after 15 s | 20 | | |
| Window opened, siren at once | 20 | | |
| Correct PIN stops the alarm | 20 | | |
| Wrong PIN refused | 20 | | |
| Works with Wi-Fi off | 10 | | |
| Phone alert arrives | 20 | | |
| False alarms in 8 hours, empty room | 1 | | |

Be open about this limit: an RC522 card's ID can be copied, so [its library says not to rely on the ID for security](https://github.com/OSSLibraries/Arduino_MFRC522v2). A PIN plus a card is stronger.

## Sharing eleven people's work

| Pair or group | Owns |
|---|---|
| 2 | Alarm rules (`alarm.h`) and its tests |
| 2 | Door, window and motion sensors |
| 2 | Relay, siren, power and safety |
| 2 | Keypad and cards |
| 2 | Phone alerts, history, remote control |
| 1 | Test results, photos, report and rehearsal |

Everyone should be able to explain the state table, because anyone may be asked about it.

## Run the logic tests

With any C++ compiler:

```
g++ -std=c++17 tests/alarm_test.cpp -o alarm_test && ./alarm_test
```
