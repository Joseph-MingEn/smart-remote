#pragma once

#include <stdint.h>

namespace xiaomi_lightbar {

bool begin();
void poll();
bool hasRemoteSerial();
uint32_t remoteSerial();
uint32_t rawPacketCount();
uint32_t validPacketCount();
bool setRemoteSerial(uint32_t serial);
bool toggle();
bool brightness(uint8_t level);
bool temperature(uint8_t step);

}  // namespace xiaomi_lightbar
