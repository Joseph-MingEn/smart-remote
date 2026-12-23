#pragma once

// Copy to secrets.h and fill in locally. Never commit or share secrets.h.
#define WIFI_SSID "YOUR_SSID"
#define WIFI_PASSWORD "YOUR_PASSWORD"
#define WIFI_API_KEY "REPLACE_WITH_RANDOM_KEY_AT_LEAST_24_CHARACTERS"

// Optional MQTT broker on the same trusted LAN (plain TCP, no TLS).
// Leave MQTT_HOST as the placeholder to keep MQTT disabled.
#define MQTT_HOST "YOUR_MQTT_BROKER_IP"
#define MQTT_PORT 1883
// Leave both empty if the broker allows anonymous clients.
#define MQTT_USERNAME ""
#define MQTT_PASSWORD ""
