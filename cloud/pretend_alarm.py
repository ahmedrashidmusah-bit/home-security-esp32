"""A pretend ESP32, for practising MQTT and AWS before you have any parts.

Run this and app.py side by side, using the same .env file. Then type:
door, window, arm, disarm or quit. It copies only the basic alarm behaviour.
"""
import json
import os
import threading
import time
from pathlib import Path

import paho.mqtt.client as mqtt

HERE = Path(__file__).parent
if (HERE / ".env").exists():
    for line in (HERE / ".env").read_text(encoding="utf-8").splitlines():
        key, equals, value = line.partition("=")
        if equals and not key.lstrip().startswith("#"):
            os.environ.setdefault(key.strip(), value.strip())

LEAVE = int(os.getenv("LEAVE_SECONDS", "30"))
ENTER = int(os.getenv("ENTER_SECONDS", "15"))
lock = threading.RLock()
state, until, door, window = "off", 0.0, 0, 0
history = []


def send_status():
    left = max(0, round(until - time.time())) if state in ("leaving", "entering") else 0
    broker.publish("home/alarm/status", json.dumps({
        "state": state, "left": left, "door": door, "window": window, "living": 0, "bedroom": 0,
        "motionReady": 1, "siren": int(state == "alarm"), "last": len(history)}))


def change(new, what, by="", bad=0, seconds=0):
    global state, until
    state, until = new, time.time() + seconds
    entry = {"id": len(history) + 1, "t": int(time.time()), "clock": "real",
             "what": what, "by": by, "bad": bad}
    history.append(entry)
    broker.publish("home/alarm/events", json.dumps(entry))
    send_status()
    print(what)


def arm(by):
    if state == "off" and not window:
        change("leaving", "Arming, please leave", by, seconds=LEAVE)


def disarm(by):
    if state != "off":
        change("off", "Disarmed", by)


def on_connect(client, userdata, flags, reason, properties):
    print("MQTT:", reason)
    client.subscribe("home/alarm/command")


def on_message(client, userdata, message):
    what, _, sent = message.payload.decode(errors="replace").partition(" ")
    if not sent.isdigit() or abs(time.time() - int(sent)) > 30:
        return print("Refused an old or broken command.")
    with lock:
        if what == "resend":
            for entry in history[-40:]:
                broker.publish("home/alarm/events", json.dumps(entry))
            send_status()
        elif what in ("arm", "disarm"):
            (arm if what == "arm" else disarm)("phone")


def clock():
    last = 0.0
    while True:
        time.sleep(0.1)
        with lock:
            if state == "leaving" and time.time() >= until:
                change("armed", "Armed")
            elif state == "entering" and time.time() >= until:
                change("alarm", "ALARM: nobody disarmed in time", bad=1)
            if time.time() - last > 30:
                last = time.time()
                send_status()


broker = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="home-alarm")
broker.on_connect, broker.on_message = on_connect, on_message
if os.getenv("MQTT_CA"):
    broker.tls_set(*(str(HERE / os.environ[k]) for k in ("MQTT_CA", "MQTT_CERT", "MQTT_KEY")))
broker.connect(os.getenv("MQTT_HOST", "127.0.0.1"), int(os.getenv("MQTT_PORT", "1883")), 60)
broker.loop_start()
threading.Thread(target=clock, daemon=True).start()

while (typed := input().strip()) != "quit":
    with lock:
        if typed == "door":
            door ^= 1
            if door and state == "armed":
                change("entering", "Door opened, countdown started", seconds=ENTER)
        elif typed == "window":
            window ^= 1
            if window and state in ("armed", "entering"):
                change("alarm", "ALARM: window opened", bad=1)
        elif typed in ("arm", "disarm"):
            (arm if typed == "arm" else disarm)("keypad")
        send_status()
