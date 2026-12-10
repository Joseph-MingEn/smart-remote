#include "api_server.h"

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>

#include "infrared/ir_receiver.h"
#include "infrared/ir_storage.h"
#include "infrared/ir_transmitter.h"
#include "radio/nrf24_radio.h"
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
constexpr unsigned long kIrSendAfterResponseMs = 150;
constexpr unsigned long kIrRepeatIntervalMs = 700;
constexpr uint8_t kMaxIrSendCount = 6;
constexpr uint16_t kWarmestKelvin = 2700;
constexpr uint16_t kCoolestKelvin = 6500;
WebServer server(kApiPort);
bool configured = false;
bool listening = false;
unsigned long last_connect_attempt_ms = 0;
bool ir_send_pending = false;
unsigned long ir_send_due_ms = 0;
uint8_t ir_send_total = 0;
uint8_t ir_send_remaining = 0;
bool ir_send_result_known = false;
bool last_ir_send_ok = false;
String ir_send_name;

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

void skipWhitespace(const char*& cursor) {
  while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' ||
         *cursor == '\n') ++cursor;
}

bool parseSingleUnsigned(const String& body, const char* key,
                         uint16_t& value) {
  if (body.length() == 0 || body.length() > 64) return false;
  const char* cursor = body.c_str();
  skipWhitespace(cursor);
  if (*cursor++ != '{') return false;
  skipWhitespace(cursor);
  if (*cursor++ != '"') return false;
  const size_t key_length = strlen(key);
  if (strncmp(cursor, key, key_length) != 0) return false;
  cursor += key_length;
  if (*cursor++ != '"') return false;
  skipWhitespace(cursor);
  if (*cursor++ != ':') return false;
  skipWhitespace(cursor);
  if (*cursor < '0' || *cursor > '9') return false;
  if (*cursor == '0' && cursor[1] >= '0' && cursor[1] <= '9') return false;
  uint32_t parsed = 0;
  do {
    parsed = parsed * 10 + (*cursor++ - '0');
    if (parsed > UINT16_MAX) return false;
  } while (*cursor >= '0' && *cursor <= '9');
  skipWhitespace(cursor);
  if (*cursor++ != '}') return false;
  skipWhitespace(cursor);
  if (*cursor != '\0') return false;
  value = static_cast<uint16_t>(parsed);
  return true;
}

bool parseNameAndCount(const String& body, String& name, uint8_t& count) {
  if (body.length() == 0 || body.length() > 64) return false;
  const char* cursor = body.c_str();
  skipWhitespace(cursor);
  if (*cursor++ != '{') return false;
  skipWhitespace(cursor);
  if (strncmp(cursor, "\"name\"", 6) != 0) return false;
  cursor += 6;
  skipWhitespace(cursor);
  if (*cursor++ != ':') return false;
  skipWhitespace(cursor);
  if (*cursor++ != '"') return false;
  const char* start = cursor;
  while ((*cursor >= 'a' && *cursor <= 'z') ||
         (*cursor >= '0' && *cursor <= '9') || *cursor == '_') {
    ++cursor;
    if (cursor - start > 15) return false;
  }
  const size_t name_length = cursor - start;
  if (*cursor++ != '"') return false;
  skipWhitespace(cursor);
  count = 1;
  if (*cursor == ',') {
    ++cursor;
    skipWhitespace(cursor);
    if (strncmp(cursor, "\"count\"", 7) != 0) return false;
    cursor += 7;
    skipWhitespace(cursor);
    if (*cursor++ != ':') return false;
    skipWhitespace(cursor);
    if (*cursor < '1' || *cursor > '0' + kMaxIrSendCount) return false;
    count = static_cast<uint8_t>(*cursor++ - '0');
    skipWhitespace(cursor);
  }
  if (*cursor++ != '}') return false;
  skipWhitespace(cursor);
  if (*cursor != '\0') return false;
  name = String(start).substring(0, name_length);
  return ir_storage::validName(name);
}

bool lightReady() {
  if (!nrf24_radio::detected() || !xiaomi_lightbar::hasRemoteSerial()) {
    sendJson(503, "{\"ok\":false,\"error\":\"light_unavailable\"}");
    return false;
  }
  return true;
}

void handleStatus() {
  if (!authorized()) return;
  const String body = String("{\"ok\":true,\"radio\":") +
                      (nrf24_radio::detected() ? "true" : "false") +
                      ",\"light_ready\":" +
                      (nrf24_radio::detected() &&
                               xiaomi_lightbar::hasRemoteSerial()
                           ? "true" : "false") +
                      ",\"ir_replay_ready\":" +
                      (ir_receiver::lastRawLength() > 0 ? "true" : "false") +
                      ",\"ir_saved_count\":" +
                      String(static_cast<unsigned>(ir_storage::count())) +
                      ",\"ir_send_pending\":" +
                      (ir_send_pending ? "true" : "false") +
                      ",\"ir_send_remaining\":" +
                      String(static_cast<unsigned>(ir_send_remaining)) +
                      ",\"last_ir_send_ok\":" +
                      (ir_send_result_known
                           ? (last_ir_send_ok ? "true" : "false") : "null") +
                      "}";
  sendJson(200, body);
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
  if (!parseSingleUnsigned(server.arg("plain"), "level", level) ||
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
  if (!parseSingleUnsigned(server.arg("plain"), "value", kelvin) ||
      kelvin < kWarmestKelvin || kelvin > kCoolestKelvin) {
    sendJson(400, "{\"ok\":false,\"error\":\"value_must_be_2700_to_6500_kelvin\"}");
    return;
  }
  if (!lightReady()) return;
  const uint8_t step = static_cast<uint8_t>(
      ((kelvin - kWarmestKelvin) * 15UL + 1900UL) /
      (kCoolestKelvin - kWarmestKelvin));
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
  if (ir_send_pending) {
    sendJson(409, "{\"ok\":false,\"error\":\"ir_send_pending\"}");
    return;
  }
  String name;
  uint8_t count = 1;
  const String request_body = server.arg("plain");
  if (request_body.length() > 0) {
    if (!parseNameAndCount(request_body, name, count)) {
      sendJson(400, "{\"ok\":false,\"error\":\"invalid_ir_name\"}");
      return;
    }
    if (!ir_storage::exists(name)) {
      sendJson(404, "{\"ok\":false,\"error\":\"ir_code_not_found\"}");
      return;
    }
  } else if (ir_receiver::lastRawLength() == 0) {
    sendJson(409, "{\"ok\":false,\"error\":\"no_learned_ir_signal\"}");
    return;
  }
  ir_send_name = name;
  ir_send_pending = true;
  ir_send_total = count;
  ir_send_remaining = count;
  ir_send_due_ms = millis() + kIrSendAfterResponseMs;
  ir_send_result_known = false;
  sendJson(202, String("{\"ok\":true,\"queued\":true,\"count\":") +
                    count + ",\"device_state_verified\":false}");
  Serial.printf("[API] ir send %s: queued x%u\n",
                name.isEmpty() ? "last" : name.c_str(), count);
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

  // Send after the HTTP handler has returned and its response is complete.
  // IR timing is sensitive to work performed inside request callbacks.
  if (ir_send_pending &&
      static_cast<int32_t>(millis() - ir_send_due_ms) >= 0) {
    const bool sent = ir_send_name.isEmpty()
                          ? ir_transmitter::sendLast()
                          : ir_transmitter::sendNamed(ir_send_name);
    Serial.printf("[API] ir send %s: %u/%u %s\n",
                  ir_send_name.isEmpty() ? "last" : ir_send_name.c_str(),
                  static_cast<unsigned>(ir_send_total - ir_send_remaining + 1),
                  static_cast<unsigned>(ir_send_total), sent ? "sent" : "failed");
    --ir_send_remaining;
    if (!sent || ir_send_remaining == 0) {
      ir_send_pending = false;
      ir_send_remaining = 0;
      last_ir_send_ok = sent;
      ir_send_result_known = true;
      ir_send_name = "";
    } else {
      ir_send_due_ms = millis() + kIrRepeatIntervalMs;
    }
  }
}

}  // namespace api_server
