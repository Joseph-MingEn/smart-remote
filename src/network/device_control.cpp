#include "device_control.h"

#include "infrared/ir_receiver.h"
#include "infrared/ir_send_queue.h"
#include "infrared/ir_storage.h"
#include "radio/nrf24_radio.h"
#include "radio/xiaomi_lightbar.h"

namespace {
void skipWhitespace(const char*& cursor) {
  while (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' ||
         *cursor == '\n') ++cursor;
}

bool parseUnsignedAt(const char*& cursor, uint16_t& value) {
  if (*cursor < '0' || *cursor > '9') return false;
  if (*cursor == '0' && cursor[1] >= '0' && cursor[1] <= '9') return false;
  uint32_t parsed = 0;
  do {
    parsed = parsed * 10 + (*cursor++ - '0');
    if (parsed > UINT16_MAX) return false;
  } while (*cursor >= '0' && *cursor <= '9');
  value = static_cast<uint16_t>(parsed);
  return true;
}
}  // namespace

namespace device_control {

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
  uint16_t parsed = 0;
  if (!parseUnsignedAt(cursor, parsed)) return false;
  skipWhitespace(cursor);
  if (*cursor++ != '}') return false;
  skipWhitespace(cursor);
  if (*cursor != '\0') return false;
  value = parsed;
  return true;
}

bool parsePlainUnsigned(const String& body, uint16_t& value) {
  if (body.length() == 0 || body.length() > 64) return false;
  const char* cursor = body.c_str();
  skipWhitespace(cursor);
  uint16_t parsed = 0;
  if (!parseUnsignedAt(cursor, parsed)) return false;
  skipWhitespace(cursor);
  if (*cursor != '\0') return false;
  value = parsed;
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
    if (*cursor < '1' || *cursor > '0' + ir_send_queue::kMaxCount) return false;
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
  return nrf24_radio::detected() && xiaomi_lightbar::hasRemoteSerial();
}

uint8_t kelvinToStep(uint16_t kelvin) {
  return static_cast<uint8_t>(((kelvin - kWarmestKelvin) * 15UL + 1900UL) /
                              (kCoolestKelvin - kWarmestKelvin));
}

String statusJson() {
  return String("{\"ok\":true,\"radio\":") +
         (nrf24_radio::detected() ? "true" : "false") +
         ",\"light_ready\":" + (lightReady() ? "true" : "false") +
         ",\"ir_replay_ready\":" +
         (ir_receiver::lastRawLength() > 0 ? "true" : "false") +
         ",\"ir_saved_count\":" +
         String(static_cast<unsigned>(ir_storage::count())) +
         ",\"ir_send_pending\":" +
         (ir_send_queue::pending() ? "true" : "false") +
         ",\"ir_send_remaining\":" +
         String(static_cast<unsigned>(ir_send_queue::remaining())) +
         ",\"last_ir_send_ok\":" +
         (ir_send_queue::resultKnown()
              ? (ir_send_queue::lastOk() ? "true" : "false") : "null") +
         "}";
}

}  // namespace device_control
