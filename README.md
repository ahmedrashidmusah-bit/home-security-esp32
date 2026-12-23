# Home security and intrusion alarm

An ESP32 home alarm with door, window and motion sensors, a siren, and a phone app. Made for COE 381, project C3.

<img src="docs/app-alarm.jpg" alt="The phone app during an alarm, showing the open door and window and the recent history" width="280">

**Tested so far**

- The alarm and history rules pass 87 checks.
- The sketch compiles for the ESP32, with and without the keypad, the phone app and the AWS option. With all three on, it fills 88% of the default program space.
- The phone page works in a browser against a pretend house.
- The AWS option passes 18 checks from page to server to MQTT to a pretend alarm, using certificates and a local broker.

**Not tested:** any real sensor, relay, siren, card reader, keypad or phone alert, and the real AWS service. The card reader code hasn't been compiled, because its library isn't installed.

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

## The phone app

The ESP32 serves the app itself, so there is nothing to install and no account to make. It shows the state, all four sensors and the last 40 events, and it can arm and disarm.

**See it now, without any parts:**

```
node tools/preview.mjs
```

Open http://localhost:8090 and sign in with `practice123`. Open http://localhost:8090/house in a second tab to open doors and windows.

**On the ESP32:**

1. In `secrets.h`, choose an `APP_PASSWORD` of 10 or more letters and numbers. Don't reuse the door PIN.
2. Fill in your Wi-Fi name and password. The ESP32 needs 2.4 GHz.
3. Upload. On a phone on the same Wi-Fi, open http://alarm.local. If that doesn't open, use the address shown in Serial Monitor.

**With no Wi-Fi, such as in a classroom:** leave `WIFI_NAME` empty and choose a `HOTSPOT_PASSWORD`. Join the "Home alarm" Wi-Fi on your phone and open http://192.168.4.1.

**Alerts on your phone:** install the free [ntfy](https://ntfy.sh) app. Make up a long random topic name, subscribe to it, and put the same name in `ALERT_TOPIC`. Anyone who knows the name can read the alerts. If the internet is down, the ESP32 keeps the alert and sends it later.

**Limits to know**

- The app works on the same Wi-Fi, not from across town. For that, use the AWS option below.
- The page uses plain HTTP on your own Wi-Fi, so someone already on that Wi-Fi could read the password. That is why it must not be the door PIN.
- Five wrong passwords lock that phone out for a minute.

## Optional: control it from anywhere with AWS

```
phone  <-->  cloud/app.py  <-->  AWS IoT Core (MQTT)  <-->  ESP32
```

**Practise on your own PC first.** Install Python and [Mosquitto](https://mosquitto.org/download/), then:

```
pip install -r cloud/requirements.txt
```

Copy `cloud/.env.example` to `cloud/.env`. Choose an `APP_PASSWORD`, set `MQTT_HOST=127.0.0.1` and `MQTT_PORT=1883`, and leave the three file names empty. Run these in two terminals:

```
python cloud/app.py
```

```
python cloud/pretend_alarm.py
```

Open http://127.0.0.1:5000. Type `door` or `window` in the second terminal and watch the page.

**Then move to AWS IoT Core.** Make one certificate for the ESP32 and another for the server.

| | ESP32 | Server |
|---|---|---|
| Client ID | `home-alarm` | `home-alarm-server` |
| May publish | `home/alarm/status`, `home/alarm/events` | `home/alarm/command` |
| May subscribe | `home/alarm/command` | `home/alarm/status`, `home/alarm/events` |

`cloud/policy-esp32.json` and `cloud/policy-server.json` hold these rules. Replace `REGION` and `ACCOUNT_ID` in each, then paste them into AWS. New to MQTT? Start with the two small programs in `examples/`.

Put the ESP32's certificate, key and endpoint in `secrets.h`, install the **PubSubClient** library, and set `USE_AWS` to 1. Put the server's files in `cloud/certs/` and fill in `cloud/.env`.

The local alarm never waits for AWS. The ESP32 also refuses any command more than 30 seconds old, so a stored "disarm" can't be used again later. If you put the server online, use HTTPS and a long password: that page can switch off the alarm.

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
| 6. Phone app, history and alerts | Unplug the router: the local alarm must still work |
| 7. AWS, if you want it | The phone works on mobile data with the home Wi-Fi out of reach |

Steps 1 to 6 cover the brief. The group's report names Blynk as a possible dashboard. This app does the same job without an account, so change that line in the report or agree on Blynk with the group.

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

Everyone should be able to explain the state table above, because anyone may be asked about it.

## Run the logic tests

With any C++ compiler:

```
g++ -std=c++17 tests/alarm_test.cpp -o alarm_test && ./alarm_test
```
