#include "mqtt_client.h"

#include <Arduino.h>
#include <PubSubClient.h>
#include <WiFi.h>

#include "api_server.h"
#include "config.h"
#include "device_control.h"
#include "infrared/ir_send_queue.h"
#include "infrared/ir_storage.h"
#include "radio/xiaomi_lightbar.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
// Older secrets.h files predate MQTT; leaving these out keeps MQTT disabled.
#ifndef MQTT_HOST
#define MQTT_HOST ""
#endif
#ifndef MQTT_PORT
#define MQTT_PORT 1883
#endif
#ifndef MQTT_USERNAME
#define MQTT_USERNAME ""
#endif
#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD ""
#endif

namespace {
constexpr unsigned long kMinRetryMs = 5000;
constexpr unsigned long kMaxRetryMs = 60000;
constexpr unsigned long kStateCheckIntervalMs = 500;
constexpr size_t kMaxPayload = 64;
constexpr size_t kMaxLoggedLength = 96;

// Momentary commands. Retained copies are cleared before subscribing so a
// stale retained command cannot fire on every reconnect.
const char* const kCommands[] = {
    "light/toggle", "light/brightness", "light/temperature",
    "ir/send",      "ir/codes",         "status",
};

WiFiClient network;
PubSubClient mqtt(network);
bool configured = false;
bool was_connected = false;
unsigned long next_attempt_ms = 0;
unsigned long retry_delay_ms = kMinRetryMs;
unsigned long last_state_check_ms = 0;
String client_id;
String last_status;
String last_codes;

String topic(const char* suffix) {
  return String(MQTT_TOPIC_PREFIX) + "/" + suffix;
}

// Serial output only: keep logs to one printable line per message.
String printable(const char* data, size_t length) {
  String text;
  const size_t shown = length < kMaxLoggedLength ? length : kMaxLoggedLength;
  text.reserve(shown + 3);
  for (size_t i = 0; i < shown; ++i) {
    const char ch = data[i];
    text += (ch >= 0x20 && ch < 0x7f) ? ch : '?';
  }
  if (length > shown) text += "...";
  return text;
}

void publish(const char* suffix, const String& payload, bool retained) {
  const String full_topic = topic(suffix);
  const bool ok = mqtt.publish(full_topic.c_str(), payload.c_str(), retained);
  Serial.printf("[MQTT] -> %s%s %s%s\n", full_topic.c_str(),
                retained ? " (retained)" : "", payload.c_str(),
                ok ? "" : " [publish failed]");
}

void publishResult(const char* command, const String& fields) {
  publish("result",
          String("{\"command\":\"") + command + "\"," + fields + "}", false);
}

void publishStatus() {
  last_status = device_control::statusJson();
  publish("status", last_status, true);
}

// Same body as GET /api/ir/codes.
String codesJson() {
  return ir_storage::ready()
      ? String("{\"ok\":true,\"names\":") + ir_storage::namesJson() + "}"
      : String("{\"ok\":false,\"error\":\"ir_storage_unavailable\"}");
}

void publishCodes() {
  last_codes = codesJson();
  publish("ir/codes", last_codes, true);
}

bool readNumber(const String& payload, const char* json_key, uint16_t& value) {
  return device_control::parsePlainUnsigned(payload, value) ||
         device_control::parseSingleUnsigned(payload, json_key, value);
}

void handleLightToggle() {
  if (!device_control::lightReady()) {
    publishResult("light/toggle", "\"ok\":false,\"error\":\"light_unavailable\"");
    return;
  }
  const bool sent = xiaomi_lightbar::toggle();
  Serial.printf("[MQTT] light toggle: %s\n", sent ? "sent" : "failed");
  publishResult("light/toggle", sent
      ? "\"ok\":true,\"sent\":true,\"device_state_verified\":false"
      : "\"ok\":false,\"error\":\"radio_send_failed\"");
}

void handleLightBrightness(const String& payload) {
  uint16_t level = 0;
  if (!readNumber(payload, "level", level) || level < 1 || level > 16) {
    publishResult("light/brightness",
                  "\"ok\":false,\"error\":\"level_must_be_1_to_16\"");
    return;
  }
  if (!device_control::lightReady()) {
    publishResult("light/brightness",
                  "\"ok\":false,\"error\":\"light_unavailable\"");
    return;
  }
  const bool sent = xiaomi_lightbar::brightness(static_cast<uint8_t>(level));
  Serial.printf("[MQTT] light brightness %u: %s\n", level,
                sent ? "sent" : "failed");
  publishResult("light/brightness", sent
      ? String("\"ok\":true,\"sent\":true,\"level\":") + level +
            ",\"device_state_verified\":false"
      : String("\"ok\":false,\"error\":\"radio_send_failed\""));
}

void handleLightTemperature(const String& payload) {
  uint16_t kelvin = 0;
  if (!readNumber(payload, "value", kelvin) ||
      kelvin < device_control::kWarmestKelvin ||
      kelvin > device_control::kCoolestKelvin) {
    publishResult("light/temperature",
                  "\"ok\":false,\"error\":\"value_must_be_2700_to_6500_kelvin\"");
    return;
  }
  if (!device_control::lightReady()) {
    publishResult("light/temperature",
                  "\"ok\":false,\"error\":\"light_unavailable\"");
    return;
  }
  const uint8_t step = device_control::kelvinToStep(kelvin);
  const bool sent = xiaomi_lightbar::temperature(step);
  Serial.printf("[MQTT] light temperature %u K -> step %u: %s\n", kelvin, step,
                sent ? "sent" : "failed");
  publishResult("light/temperature", sent
      ? String("\"ok\":true,\"sent\":true,\"step\":") + step +
            ",\"device_state_verified\":false"
      : String("\"ok\":false,\"error\":\"radio_send_failed\""));
}

// Accepts the HTTP body `{"name":"lamp_on","count":6}` or a bare `lamp_on`.
void handleIrSend(const String& payload) {
  if (ir_send_queue::pending()) {
    publishResult("ir/send", "\"ok\":false,\"error\":\"ir_send_pending\"");
    return;
  }
  String name;
  uint8_t count = 1;
  String trimmed = payload;
  trimmed.trim();
  const bool valid = trimmed.startsWith("{")
      ? device_control::parseNameAndCount(trimmed, name, count)
      : ir_storage::validName(trimmed);
  if (!valid) {
    publishResult("ir/send", "\"ok\":false,\"error\":\"invalid_ir_name\"");
    return;
  }
  if (!trimmed.startsWith("{")) name = trimmed;
  switch (ir_send_queue::enqueue(name, count, "MQTT")) {
    case ir_send_queue::EnqueueResult::kQueued:
      publishResult("ir/send", String("\"ok\":true,\"queued\":true,\"name\":\"") +
                                   name + "\",\"count\":" + count +
                                   ",\"device_state_verified\":false");
      return;
    case ir_send_queue::EnqueueResult::kBusy:
      publishResult("ir/send", "\"ok\":false,\"error\":\"ir_send_pending\"");
      return;
    case ir_send_queue::EnqueueResult::kNotFound:
      publishResult("ir/send", "\"ok\":false,\"error\":\"ir_code_not_found\"");
      return;
    case ir_send_queue::EnqueueResult::kNoLearnedSignal:
      publishResult("ir/send",
                    "\"ok\":false,\"error\":\"no_learned_ir_signal\"");
      return;
  }
}

void onMessage(char* raw_topic, uint8_t* raw_payload, unsigned int length) {
  // PubSubClient reuses one buffer for input and output, so copy both before
  // any publish below overwrites them.
  const String full_topic(raw_topic);
  const String shown = printable(reinterpret_cast<const char*>(raw_payload),
                                 length);
  Serial.printf("[MQTT] <- %s %s\n",
                printable(full_topic.c_str(), full_topic.length()).c_str(),
                shown.c_str());
  if (length == 0) {
    Serial.println("[MQTT] Empty payload ignored.");
    return;
  }
  if (length > kMaxPayload) {
    publishResult("unknown", "\"ok\":false,\"error\":\"payload_too_large\"");
    return;
  }
  char payload_text[kMaxPayload + 1];
  memcpy(payload_text, raw_payload, length);
  payload_text[length] = '\0';
  const String payload(payload_text);

  const String command_prefix = topic("cmd/");
  if (!full_topic.startsWith(command_prefix)) return;
  const String command = full_topic.substring(command_prefix.length());

  if (command == "light/toggle") {
    handleLightToggle();
  } else if (command == "light/brightness") {
    handleLightBrightness(payload);
  } else if (command == "light/temperature") {
    handleLightTemperature(payload);
  } else if (command == "ir/send") {
    handleIrSend(payload);
  } else if (command == "ir/codes") {
    publishCodes();
  } else if (command == "status") {
    publishStatus();
  } else {
    publishResult("unknown", "\"ok\":false,\"error\":\"unknown_command\"");
  }
}

const char* stateName(int state) {
  switch (state) {
    case MQTT_CONNECTION_TIMEOUT: return "connection timeout";
    case MQTT_CONNECTION_LOST: return "connection lost";
    case MQTT_CONNECT_FAILED: return "broker unreachable";
    case MQTT_DISCONNECTED: return "disconnected";
    case MQTT_CONNECT_BAD_PROTOCOL: return "bad protocol";
    case MQTT_CONNECT_BAD_CLIENT_ID: return "client id rejected";
    case MQTT_CONNECT_UNAVAILABLE: return "broker unavailable";
    case MQTT_CONNECT_BAD_CREDENTIALS: return "bad username or password";
    case MQTT_CONNECT_UNAUTHORIZED: return "not authorized";
    default: return "unknown";
  }
}

void connect() {
  if (client_id.isEmpty()) {
    uint8_t mac[6] = {};
    WiFi.macAddress(mac);
    char id[24];
    snprintf(id, sizeof(id), "smart-remote-%02x%02x%02x", mac[3], mac[4],
             mac[5]);
    client_id = id;
  }
  const String availability = topic("availability");
  const bool has_user = strlen(MQTT_USERNAME) > 0;
  Serial.println("[MQTT] Connecting to configured broker...");
  // Blocks for up to a few seconds when the broker host is unreachable.
  const bool connected = mqtt.connect(
      client_id.c_str(), has_user ? MQTT_USERNAME : nullptr,
      has_user ? MQTT_PASSWORD : nullptr, availability.c_str(), 1, true,
      "offline");
  if (!connected) {
    const int state = mqtt.state();
    Serial.printf("[MQTT] Connect failed (%d): %s; retry in %lus\n", state,
                  stateName(state), retry_delay_ms / 1000);
    next_attempt_ms = millis() + retry_delay_ms;
    retry_delay_ms = retry_delay_ms * 2 > kMaxRetryMs ? kMaxRetryMs
                                                      : retry_delay_ms * 2;
    return;
  }
  retry_delay_ms = kMinRetryMs;
  was_connected = true;
  Serial.printf("[MQTT] Connected as %s; topics under %s/\n",
                client_id.c_str(), MQTT_TOPIC_PREFIX);
  for (const char* command : kCommands) {
    const String command_topic = topic("cmd/") + command;
    mqtt.publish(command_topic.c_str(), "", true);
  }
  const String command_filter = topic("cmd/#");
  if (!mqtt.subscribe(command_filter.c_str(), 0)) {
    Serial.println("[MQTT] Subscribe failed; reconnecting.");
    mqtt.disconnect();
    return;
  }
  Serial.printf("[MQTT] Subscribed %s\n", command_filter.c_str());
  publish("availability", "online", true);
  publishStatus();
  publishCodes();
  last_state_check_ms = millis();
}
}  // namespace

namespace mqtt_client {

void begin() {
  configured = strlen(MQTT_HOST) > 0 &&
               strcmp(MQTT_HOST, "YOUR_MQTT_BROKER_IP") != 0;
  if (!configured) {
    Serial.println("[MQTT] Disabled: set MQTT_HOST in include/secrets.h.");
    return;
  }
  if (!api_server::wifiEnabled()) {
    configured = false;
    Serial.println("[MQTT] Disabled: Wi-Fi is not configured.");
    return;
  }
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  mqtt.setBufferSize(512);
  mqtt.setKeepAlive(15);
  mqtt.setSocketTimeout(3);
  Serial.println("[MQTT] Enabled; waiting for Wi-Fi.");
}

void poll() {
  if (!configured) return;
  if (WiFi.status() != WL_CONNECTED) {
    if (was_connected) {
      was_connected = false;
      Serial.println("[MQTT] Wi-Fi lost; MQTT paused.");
    }
    return;
  }
  if (!mqtt.connected()) {
    if (was_connected) {
      was_connected = false;
      Serial.printf("[MQTT] Disconnected (%d): %s\n", mqtt.state(),
                    stateName(mqtt.state()));
      next_attempt_ms = millis() + kMinRetryMs;
    }
    if (static_cast<int32_t>(millis() - next_attempt_ms) >= 0) connect();
    return;
  }
  mqtt.loop();

  // Mirror device changes (IR queue progress, serial ir save/delete) to the
  // retained status and code-list topics.
  const unsigned long now = millis();
  if (now - last_state_check_ms >= kStateCheckIntervalMs) {
    last_state_check_ms = now;
    if (device_control::statusJson() != last_status) publishStatus();
    if (codesJson() != last_codes) publishCodes();
  }
}

}  // namespace mqtt_client
