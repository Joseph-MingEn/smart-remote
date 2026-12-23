#pragma once

#include <Arduino.h>

// Request parsing and device state shared by the HTTP API and MQTT so both
// transports accept the same payloads and report the same status.
namespace device_control {

constexpr uint16_t kWarmestKelvin = 2700;
constexpr uint16_t kCoolestKelvin = 6500;

// Parses `{"<key>":<unsigned>}`, as the HTTP API accepts.
bool parseSingleUnsigned(const String& body, const char* key, uint16_t& value);
// Parses a bare unsigned decimal such as `8`, as MQTT also accepts.
bool parsePlainUnsigned(const String& body, uint16_t& value);
// Parses `{"name":"lamp_on"}` or `{"name":"lamp_on","count":6}` in that order.
bool parseNameAndCount(const String& body, String& name, uint8_t& count);

bool lightReady();
uint8_t kelvinToStep(uint16_t kelvin);
String statusJson();

}  // namespace device_control
