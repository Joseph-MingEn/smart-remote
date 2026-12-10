#pragma once

#include <Arduino.h>

namespace ir_transmitter {

void begin();
bool sendLast();
bool sendNamed(const String& name);
bool sendNecDiagnostic(uint32_t data, uint16_t repeats);

}  // namespace ir_transmitter
