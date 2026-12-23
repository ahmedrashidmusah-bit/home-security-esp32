"""The phone app, away from home: phone <-> this server <-> AWS IoT Core <-> ESP32.

It serves the same page as the ESP32 and answers the same requests.
"""
import hmac
import json
import os
import threading
import time
from pathlib import Path

import paho.mqtt.client as mqtt
from flask import Flask, Response, jsonify, request

HERE = Path(__file__).parent


def read_env(path):
    if path.exists():
        for line in path.read_text(encoding="utf-8").splitlines():
            key, equals, value = line.partition("=")
            if equals and not key.lstrip().startswith("#"):
                os.environ.setdefault(key.strip(), value.strip())


read_env(HERE / ".env")
PASSWORD = os.getenv("APP_PASSWORD", "")
if len(PASSWORD) < 10:
    raise SystemExit("Choose an APP_PASSWORD of 10 or more characters in cloud/.env")

source = (HERE.parent / "security" / "phone_page.h").read_text(encoding="utf-8")
PAGE = source.split('R"PAGE(', 1)[1].split(')PAGE"', 1)[0]

lock = threading.Lock()
status = None       # the last thing the alarm said
heard_at = 0.0
events = {}         # by id, so a repeat changes nothing


def command(what):
    # The time stops an old command from being used again later.
    return broker.publish("home/alarm/command", f"{what} {int(time.time())}")


def on_connect(client, userdata, flags, reason, properties):
    print("MQTT:", reason)
    if not reason.is_failure:
        client.subscribe([("home/alarm/status", 0), ("home/alarm/events", 0)])


def on_subscribe(client, userdata, mid, reasons, properties):
    command("resend")   # ask for the current state and history


def on_message(client, userdata, message):
    global status, heard_at
    try:
        data = json.loads(message.payload)
        with lock:
            if message.topic.endswith("/status"):
                if status and data["last"] < status["last"]:
                    events.clear()      # the ESP32 was wiped and is counting again
                status, heard_at = data, time.monotonic()
            else:
                events[int(data["id"])] = data
                for old in sorted(events)[:-40]:
                    del events[old]
    except (ValueError, KeyError, TypeError):
        print("Ignored a message that isn't from the alarm.")


broker = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="home-alarm-server")
broker.on_connect, broker.on_subscribe, broker.on_message = on_connect, on_subscribe, on_message
if os.getenv("MQTT_CA"):
    broker.tls_set(*(str(HERE / os.environ[k]) for k in ("MQTT_CA", "MQTT_CERT", "MQTT_KEY")))
broker.connect_async(os.getenv("MQTT_HOST", "127.0.0.1"), int(os.getenv("MQTT_PORT", "1883")), 60)
broker.loop_start()

app = Flask(__name__)
wrong = {}          # address -> times of recent wrong passwords


@app.before_request
def check_password():
    if not request.path.startswith("/api/"):
        return None
    now, who = time.monotonic(), request.remote_addr
    with lock:
        recent = [t for t in wrong.get(who, []) if now - t < 60]
        if len(recent) >= 5:
            return "Too many wrong passwords. Wait a minute.", 429
        given = request.headers.get("X-App-Password", "")
        if hmac.compare_digest(given.encode(), PASSWORD.encode()):
            wrong.pop(who, None)
            return None
        if len(wrong) > 1000:
            wrong.clear()
        wrong[who] = recent + [now]
    return "Wrong password.", 401


@app.get("/")
def page():
    return Response(PAGE, headers={"Content-Security-Policy":
        "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; "
        "connect-src 'self'; img-src data:; frame-ancestors 'none'"})


@app.get("/api/status")
def get_status():
    with lock:
        age = time.monotonic() - heard_at
        if status is None or age > 75:      # it speaks every 30 seconds
            return "The alarm is offline.", 503
        return jsonify({**status, "left": max(0, round(status["left"] - age))})


@app.get("/api/history")
def get_history():
    with lock:
        return jsonify([events[i] for i in sorted(events, reverse=True)])


@app.post("/api/<any(arm, disarm):what>")
def ask(what):
    if not broker.is_connected():
        return "The alarm is offline.", 503
    command(what)
    return "Sent.", 202


if __name__ == "__main__":
    app.run(host="127.0.0.1", port=int(os.getenv("PORT", "5000")))
