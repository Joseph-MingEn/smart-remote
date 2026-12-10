#pragma once

#include <Arduino.h>

namespace ir_storage {

constexpr uint16_t kMaxRawEntries = 1024;
constexpr size_t kMaxCodes = 8;

bool begin();
bool ready();
bool validName(const String& name);
bool exists(const String& name);
bool save(const String& name, const uint16_t* raw, uint16_t length);
bool load(const String& name, uint16_t*& raw, uint16_t& length);
bool remove(const String& name);
size_t count();
String namesJson();
void printList();

}  // namespace ir_storage
