#include "xiaomi_lightbar.h"

#include <Arduino.h>

#include "nrf24_radio.h"

namespace {
constexpr uint8_t kPreamble[8] = {0x53, 0x39, 0x14, 0xDD,
                                  0x1C, 0x49, 0x34, 0x12};
constexpr uint8_t kChannels[] = {6, 15, 43, 68};
constexpr uint8_t kRxPayloadSize = 12;
constexpr uint8_t kTxPayloadSize = 17;
constexpr uint64_t kRxAddress = 0x533914DD1CULL;
constexpr uint64_t kTxAddress = 0x5555555555ULL;
constexpr unsigned long kChannelDwellMs = 250;
uint32_t serial_id = 0;
bool serial_known = false;
uint8_t sequence = 0;
uint8_t channel_index = 0;
unsigned long channel_since_ms = 0;
uint32_t raw_packet_count = 0;
uint32_t valid_packet_count = 0;

uint16_t checksum(const uint8_t* data, size_t length) {
  uint16_t crc = 0xFFFE;
  for (size_t i = 0; i < length; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                           : static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

void listen() {
  RF24& radio = nrf24_radio::device();
  radio.stopListening();
  radio.setPayloadSize(kRxPayloadSize);
  radio.openReadingPipe(1, kRxAddress);
  radio.setChannel(kChannels[channel_index]);
  radio.startListening();
  channel_since_ms = millis();
}

// The receive address consumes the first five preamble bytes. With this RF24
// setup, the 12-byte payload begins at the remaining three preamble bytes.
bool decode(const uint8_t* raw, uint8_t* frame) {
  memcpy(frame, kPreamble, 5);
  memcpy(frame + 5, raw, kRxPayloadSize);
  if (memcmp(frame, kPreamble, sizeof(kPreamble)) != 0) return false;
  const uint16_t expected =
      (static_cast<uint16_t>(frame[15]) << 8) | frame[16];
  return frame[11] == 0xFF && checksum(frame, 15) == expected;
}

bool transmit(uint8_t command, uint8_t option) {
  if (!nrf24_radio::detected()) {
    Serial.println("[ERROR][LIGHT] Radio unavailable.");
    return false;
  }
  if (!serial_known) {
    Serial.println("[ERROR][LIGHT] No remote ID.");
    return false;
  }

  uint8_t frame[kTxPayloadSize] = {};
  memcpy(frame, kPreamble, sizeof(kPreamble));
  frame[8] = (serial_id >> 16) & 0xFF;
  frame[9] = (serial_id >> 8) & 0xFF;
  frame[10] = serial_id & 0xFF;
  frame[11] = 0xFF;
  frame[12] = ++sequence;
  frame[13] = command;
  frame[14] = option;
  const uint16_t crc = checksum(frame, 15);
  frame[15] = crc >> 8;
  frame[16] = crc & 0xFF;

  RF24& radio = nrf24_radio::device();
  radio.stopListening();
  radio.setPayloadSize(kTxPayloadSize);
  radio.openWritingPipe(kTxAddress);
  Serial.printf("[LIGHT] transmitting command 0x%02X option 0x%02X...\n",
                command, option);
  bool transmitted = false;
  for (uint8_t channel : kChannels) {
    radio.setChannel(channel);
    for (uint8_t i = 0; i < 10; ++i) {
      transmitted = radio.write(frame, sizeof(frame)) || transmitted;
      delay(10);
    }
  }
  listen();
  if (transmitted) {
    Serial.println("[LIGHT] command sent (lamp response unverified)");
  } else {
    Serial.println("[ERROR][LIGHT] Radio transmission failed.");
  }
  return transmitted;
}
}  // namespace

namespace xiaomi_lightbar {

bool begin() {
  if (!nrf24_radio::detected()) return false;
  RF24& radio = nrf24_radio::device();
  if (!radio.setDataRate(RF24_2MBPS)) {
    Serial.println("[ERROR][LIGHT] Could not set 2 Mbps radio rate.");
    return false;
  }
  radio.setPALevel(RF24_PA_LOW);
  radio.disableCRC();
  radio.setAutoAck(false);
  radio.disableDynamicPayloads();
  radio.setAddressWidth(5);
  radio.setRetries(0, 0);
  listen();
  Serial.println("[LIGHT] Listening for original remote ID on channels 6/15/43/68");
  return true;
}

void poll() {
  if (!nrf24_radio::detected()) return;
  RF24& radio = nrf24_radio::device();
  while (radio.available()) {
    uint8_t raw[kRxPayloadSize];
    uint8_t frame[kTxPayloadSize] = {};
    radio.read(raw, sizeof(raw));
    ++raw_packet_count;
    if (decode(raw, frame)) {
      ++valid_packet_count;
      const uint32_t observed = (static_cast<uint32_t>(frame[8]) << 16) |
                                (static_cast<uint32_t>(frame[9]) << 8) |
                                frame[10];
      sequence = frame[12];
      if (!serial_known || observed != serial_id) {
        serial_id = observed;
        serial_known = true;
        Serial.printf("[LIGHT] Remote ID captured: 0x%06lX\n",
                      static_cast<unsigned long>(serial_id));
      }
    }
  }
  if (millis() - channel_since_ms >= kChannelDwellMs) {
    channel_index = (channel_index + 1) % sizeof(kChannels);
    listen();
  }
}

bool hasRemoteSerial() { return serial_known; }

uint32_t remoteSerial() { return serial_id; }

uint32_t rawPacketCount() { return raw_packet_count; }

uint32_t validPacketCount() { return valid_packet_count; }

bool setRemoteSerial(uint32_t serial) {
  if (serial > 0xFFFFFF) return false;
  serial_id = serial;
  serial_known = true;
  sequence = static_cast<uint8_t>(esp_random());
  Serial.printf("[LIGHT] Remote ID set: 0x%06lX\n",
                static_cast<unsigned long>(serial_id));
  return true;
}

bool toggle() {
  return transmit(0x01, 0x00);
}

bool brightness(uint8_t level) {
  if (level < 1 || level > 16) return false;
  // Saturate to minimum, then move up 0..15 steps.
  if (!transmit(0x05, 0xF0)) return false;
  return transmit(0x04, level - 1);
}

bool temperature(uint8_t step) {
  if (step > 15) return false;
  // Saturate to warmest, then move cooler by 0..15 steps.
  if (!transmit(0x03, 0xF0)) return false;
  return transmit(0x02, step);
}

}  // namespace xiaomi_lightbar
