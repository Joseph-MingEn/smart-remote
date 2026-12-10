#include "ir_receiver.h"

#include <Arduino.h>
#include <IRrecv.h>
#include <IRremoteESP8266.h>
#include <IRutils.h>

#include "pins.h"

namespace {
constexpr uint16_t kCaptureBufferSize = 1024;
constexpr uint8_t kCaptureTimeoutMs = 50;
constexpr uint16_t kMinUnknownSize = 12;

IRrecv receiver(IR_RX_PIN, kCaptureBufferSize, kCaptureTimeoutMs, true);
decode_results result;
uint32_t capture_count = 0;
uint16_t* last_raw = nullptr;
uint16_t last_raw_length = 0;
bool learn_armed = false;

void saveReplayableCapture() {
  // Ignore incomplete captures and short repeat frames; keep the previous
  // complete command available for replay.
  if (!learn_armed || result.overflow ||
      result.rawlen < kMinUnknownSize + 1) return;
  const uint16_t length = getCorrectedRawLength(&result);
  uint16_t* copy = resultToRawArray(&result);
  if (copy == nullptr) {
    Serial.println("[ERROR][IR-RX] Could not save capture for replay.");
    return;
  }
  delete[] last_raw;
  last_raw = copy;
  last_raw_length = length;
  learn_armed = false;
  Serial.printf("[IR-RX] Replay ready: %u raw entries\n", last_raw_length);
}

void printCapture() {
  const String protocol = typeToString(result.decode_type, result.repeat);
  Serial.printf("[IR-RX] Protocol: %s\n", protocol.c_str());

  if (result.decode_type == UNKNOWN || hasACState(result.decode_type)) {
    Serial.println("[IR-RX] Address: n/a");
    Serial.println("[IR-RX] Command: n/a");
  } else {
    Serial.printf("[IR-RX] Address: 0x%lX\n",
                  static_cast<unsigned long>(result.address));
    Serial.printf("[IR-RX] Command: 0x%lX\n",
                  static_cast<unsigned long>(result.command));
    Serial.printf("[IR-RX] Data: 0x%s\n",
                  uint64ToString(result.value, 16).c_str());
  }
  Serial.printf("[IR-RX] Bits: %u\n", result.bits);
  Serial.printf("[IR-RX] Raw entries: %u\n",
                result.rawlen > 0 ? result.rawlen - 1 : 0);
  Serial.print("[IR-RX] Raw (us): ");
  for (uint16_t i = 1; i < result.rawlen; ++i) {
    if (i > 1) Serial.print(',');
    Serial.print(static_cast<uint32_t>(result.rawbuf[i]) * kRawTick);
    if (i % 64 == 0) yield();
  }
  Serial.println();

  if (hasACState(result.decode_type)) {
    Serial.print("[IR-RX] State: ");
    const uint16_t state_bytes = (result.bits + 7) / 8;
    for (uint16_t i = 0; i < state_bytes; ++i) {
      Serial.printf("%02X", result.state[i]);
    }
    Serial.println();
  }

  if (result.overflow) {
    Serial.println("[ERROR][IR-RX] Capture buffer overflow; raw data is incomplete.");
  }
  Serial.println("[IR-RX] End");
}
}  // namespace

namespace ir_receiver {

void begin() {
  receiver.setUnknownThreshold(kMinUnknownSize);
  receiver.enableIRIn();
  Serial.printf("[IR-RX] Ready on GPIO%d (buffer=%u, timeout=%ums)\n",
                IR_RX_PIN, kCaptureBufferSize, kCaptureTimeoutMs);
}

void poll() {
  if (!receiver.decode(&result)) return;
  ++capture_count;
  printCapture();
  saveReplayableCapture();
}

uint32_t captureCount() { return capture_count; }

const uint16_t* lastRawData() { return last_raw; }

uint16_t lastRawLength() { return last_raw_length; }

void armLearning() {
  learn_armed = true;
  Serial.println("[IR-RX] Learning armed for next complete signal.");
}

bool isLearning() { return learn_armed; }

void pause() { receiver.disableIRIn(); }

void resume() { receiver.enableIRIn(); }

}  // namespace ir_receiver
