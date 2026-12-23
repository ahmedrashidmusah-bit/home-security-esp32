"""The smallest useful MQTT program for a computer: listen on one topic, talk on another.

Mosquitto on this PC:  python hello.py 127.0.0.1
AWS IoT Core:          python hello.py ENDPOINT CA_FILE CERTIFICATE_FILE KEY_FILE
"""
import sys

import paho.mqtt.client as mqtt

host, *files = sys.argv[1:]


def on_connect(client, userdata, flags, reason, properties):
    print("Connected:", reason)
    client.subscribe("hello/up")


def on_message(client, userdata, message):
    print(message.topic, message.payload.decode())


client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="hello-pc")
client.on_connect, client.on_message = on_connect, on_message
if files:
    client.tls_set(*files)           # the CA, our certificate, our private key
client.connect(host, 8883 if files else 1883)
client.loop_start()                  # receives in the background

while text := input("Type a message for the ESP32, or press Enter to stop: "):
    client.publish("hello/down", text)
client.loop_stop()
