#include "api_server.h"

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>

#include "device_control.h"
#include "infrared/ir_send_queue.h"
#include "infrared/ir_storage.h"
#include "radio/xiaomi_lightbar.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define WIFI_API_KEY ""
#endif

namespace {
constexpr uint16_t kApiPort = 80;
constexpr unsigned long kReconnectIntervalMs = 10000;
WebServer server(kApiPort);
bool configured = false;
bool listening = false;
unsigned long last_connect_attempt_ms = 0;

void sendJson(int status, const String& body) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(status, "application/json", body);
}

bool authorized() {
  const String supplied = server.header("X-API-Key");
  const size_t expected_length = strlen(WIFI_API_KEY);
  if (supplied.length() != expected_length) {
    sendJson(401, "{\"ok\":false,\"error\":\"unauthorized\"}");
    return false;
  }
  uint8_t difference = 0;
  for (size_t i = 0; i < expected_length; ++i) {
    difference |= static_cast<uint8_t>(supplied[i] ^ WIFI_API_KEY[i]);
  }
  if (difference != 0) {
    sendJson(401, "{\"ok\":false,\"error\":\"unauthorized\"}");
    return false;
  }
  return true;
}

bool lightReady() {
  if (!device_control::lightReady()) {
    sendJson(503, "{\"ok\":false,\"error\":\"light_unavailable\"}");
    return false;
  }
  return true;
}

void handleStatus() {
  if (!authorized()) return;
  sendJson(200, device_control::statusJson());
}

void handleIrCodes() {
  if (!authorized()) return;
  if (!ir_storage::ready()) {
    sendJson(503, "{\"ok\":false,\"error\":\"ir_storage_unavailable\"}");
    return;
  }
  sendJson(200, String("{\"ok\":true,\"names\":") +
                    ir_storage::namesJson() + "}");
}

void handleToggle() {
  if (!authorized() || !lightReady()) return;
  const bool sent = xiaomi_lightbar::toggle();
  sendJson(sent ? 200 : 502, sent
      ? "{\"ok\":true,\"sent\":true,\"device_state_verified\":false}"
      : "{\"ok\":false,\"error\":\"radio_send_failed\"}");
  Serial.printf("[API] light toggle: %s\n", sent ? "sent" : "failed");
}

void handleBrightness() {
  if (!authorized()) return;
  uint16_t level = 0;
  if (!device_control::parseSingleUnsigned(server.arg("plain"), "level",
                                           level) ||
      level < 1 || level > 16) {
    sendJson(400, "{\"ok\":false,\"error\":\"level_must_be_1_to_16\"}");
    return;
  }
  if (!lightReady()) return;
  const bool sent = xiaomi_lightbar::brightness(static_cast<uint8_t>(level));
  sendJson(sent ? 200 : 502, sent
      ? "{\"ok\":true,\"sent\":true,\"device_state_verified\":false}"
      : "{\"ok\":false,\"error\":\"radio_send_failed\"}");
  Serial.printf("[API] light brightness %u: %s\n", level,
                sent ? "sent" : "failed");
}

void handleTemperature() {
  if (!authorized()) return;
  uint16_t kelvin = 0;
  if (!device_control::parseSingleUnsigned(server.arg("plain"), "value",
                                           kelvin) ||
      kelvin < device_control::kWarmestKelvin ||
      kelvin > device_control::kCoolestKelvin) {
    sendJson(400, "{\"ok\":false,\"error\":\"value_must_be_2700_to_6500_kelvin\"}");
    return;
  }
  if (!lightReady()) return;
  const uint8_t step = device_control::kelvinToStep(kelvin);
  const bool sent = xiaomi_lightbar::temperature(step);
  const String body = sent
      ? String("{\"ok\":true,\"sent\":true,\"step\":") + step +
            ",\"device_state_verified\":false}"
      : "{\"ok\":false,\"error\":\"radio_send_failed\"}";
  sendJson(sent ? 200 : 502, body);
  Serial.printf("[API] light temperature %u K -> step %u: %s\n",
                kelvin, step, sent ? "sent" : "failed");
}

void handleIrSend() {
  if (!authorized()) return;
  if (ir_send_queue::pending()) {
    sendJson(409, "{\"ok\":false,\"error\":\"ir_send_pending\"}");
    return;
  }
  String name;
  uint8_t count = 1;
  const String request_body = server.arg("plain");
  if (request_body.length() > 0 &&
      !device_control::parseNameAndCount(request_body, name, count)) {
    sendJson(400, "{\"ok\":false,\"error\":\"invalid_ir_name\"}");
    return;
  }
  switch (ir_send_queue::enqueue(name, count, "API")) {
    case ir_send_queue::EnqueueResult::kQueued:
      sendJson(202, String("{\"ok\":true,\"queued\":true,\"count\":") +
                        count + ",\"device_state_verified\":false}");
      return;
    case ir_send_queue::EnqueueResult::kBusy:
      sendJson(409, "{\"ok\":false,\"error\":\"ir_send_pending\"}");
      return;
    case ir_send_queue::EnqueueResult::kNotFound:
      sendJson(404, "{\"ok\":false,\"error\":\"ir_code_not_found\"}");
      return;
    case ir_send_queue::EnqueueResult::kNoLearnedSignal:
      sendJson(409, "{\"ok\":false,\"error\":\"no_learned_ir_signal\"}");
      return;
  }
}
}  // namespace

namespace api_server {

void begin() {
  configured = strlen(WIFI_SSID) > 0 &&
               strcmp(WIFI_SSID, "YOUR_SSID") != 0 &&
               strcmp(WIFI_PASSWORD, "YOUR_PASSWORD") != 0 &&
               strlen(WIFI_API_KEY) >= 24 &&
               strcmp(WIFI_API_KEY,
                      "REPLACE_WITH_RANDOM_KEY_AT_LEAST_24_CHARACTERS") != 0;
  if (!configured) {
    Serial.println("[WIFI] Disabled: configure include/secrets.h locally.");
    return;
  }

  const char* request_headers[] = {"X-API-Key"};
  server.collectHeaders(request_headers, 1);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/light/toggle", HTTP_POST, handleToggle);
  server.on("/api/light/brightness", HTTP_POST, handleBrightness);
  server.on("/api/light/temperature", HTTP_POST, handleTemperature);
  server.on("/api/ir/codes", HTTP_GET, handleIrCodes);
  server.on("/api/ir/send", HTTP_POST, handleIrSend);
  server.onNotFound([]() {
    if (!authorized()) return;
    sendJson(404, "{\"ok\":false,\"error\":\"not_found\"}");
  });

  WiFi.persistent(false);
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
    const auto reason = static_cast<wifi_err_reason_t>(info.wifi_sta_disconnected.reason);
    Serial.printf("[WIFI] Disconnected (%u): %s\n", static_cast<unsigned>(reason),
                  WiFi.disconnectReasonName(reason));
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  last_connect_attempt_ms = millis();
  Serial.println("[WIFI] Connecting to configured SSID...");
}

void poll() {
  if (!configured) return;
  if (WiFi.status() == WL_CONNECTED) {
    if (!listening) {
      server.begin();
      listening = true;
      Serial.printf("[WIFI] Connected; API at http://%s:%u\n",
                    WiFi.localIP().toString().c_str(), kApiPort);
    }
    server.handleClient();
  } else {
    if (listening) {
      server.close();
      listening = false;
      Serial.println("[WIFI] Disconnected; API stopped.");
    }
    const unsigned long now = millis();
    if (now - last_connect_attempt_ms >= kReconnectIntervalMs) {
      last_connect_attempt_ms = now;
      WiFi.reconnect();
      Serial.println("[WIFI] Reconnecting...");
    }
  }
}

bool wifiEnabled() { return configured; }

}  // namespace api_server
