#pragma once

#include <stdint.h>

constexpr unsigned long SERIAL_BAUD_RATE = 115200;
// Captured from the original Xiaomi knob and verified by a real lamp toggle.
// Set to 0 to require a fresh capture or `light serial 0x...` after each boot.
constexpr uint32_t LIGHT_REMOTE_SERIAL = 0xCF3514;
// All MQTT topics live under this prefix, e.g. smart-remote/cmd/ir/send.
constexpr char MQTT_TOPIC_PREFIX[] = "smart-remote";
