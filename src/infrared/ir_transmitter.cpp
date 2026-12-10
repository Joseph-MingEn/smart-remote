#include "ir_transmitter.h"

#include <Arduino.h>
#include <IRsend.h>

#include "ir_receiver.h"
#include "ir_storage.h"
#include "pins.h"

namespace {
constexpr uint16_t kCarrierKHz = 38;
IRsend transmitter(IR_TX_PIN);

bool sendRaw(const uint16_t* raw, uint16_t length) {
  if (raw == nullptr || length == 0) return false;
  Serial.printf("[IR-TX] Sending %u raw entries at %u kHz...\n",
                length, kCarrierKHz);
  ir_receiver::pause();
  transmitter.sendRaw(raw, length, kCarrierKHz);
  delay(50);  // Let reflected IR settle before listening again.
  ir_receiver::resume();
  Serial.println("[IR-TX] command sent; verify the target device responded");
  return true;
}
}  // namespace

namespace ir_transmitter {

void begin() {
  transmitter.begin();
  Serial.printf("[IR-TX] Ready on GPIO%d (carrier=%u kHz); idle until commanded\n",
                IR_TX_PIN, kCarrierKHz);
}

bool sendLast() {
  const uint16_t* raw = ir_receiver::lastRawData();
  const uint16_t length = ir_receiver::lastRawLength();
  if (raw == nullptr || length == 0) {
    Serial.println("[ERROR][IR-TX] No saved capture. Run ir learn, then press an IR remote.");
    return false;
  }

  return sendRaw(raw, length);
}

bool sendNamed(const String& name) {
  uint16_t* raw = nullptr;
  uint16_t length = 0;
  if (!ir_storage::load(name, raw, length)) {
    Serial.printf("[ERROR][IR-TX] Saved code unavailable: %s\n", name.c_str());
    return false;
  }
  Serial.printf("[IR-TX] Loaded saved code: %s\n", name.c_str());
  const bool sent = sendRaw(raw, length);
  free(raw);
  return sent;
}

bool sendNecDiagnostic(uint32_t data, uint16_t repeats) {
  Serial.printf("[IR-TX] Diagnostic NEC 0x%08lX (repeats=%u)...\n",
                static_cast<unsigned long>(data), repeats);
  ir_receiver::pause();
  transmitter.sendNEC(data, 32, repeats);
  delay(50);
  ir_receiver::resume();
  Serial.println("[IR-TX] diagnostic command sent; verify the target device responded");
  return true;
}

}  // namespace ir_transmitter
