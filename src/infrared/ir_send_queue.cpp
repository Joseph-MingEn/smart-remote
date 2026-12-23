#include "ir_send_queue.h"

#include "ir_receiver.h"
#include "ir_storage.h"
#include "ir_transmitter.h"

namespace {
constexpr unsigned long kSendAfterEnqueueMs = 150;
constexpr unsigned long kRepeatIntervalMs = 700;

bool send_pending = false;
unsigned long send_due_ms = 0;
uint8_t send_total = 0;
uint8_t send_remaining = 0;
bool result_known = false;
bool last_ok = false;
String send_name;
const char* send_source = "API";

const char* displayName() {
  return send_name.isEmpty() ? "last" : send_name.c_str();
}
}  // namespace

namespace ir_send_queue {

EnqueueResult enqueue(const String& name, uint8_t count, const char* source) {
  if (send_pending) return EnqueueResult::kBusy;
  if (name.isEmpty()) {
    if (ir_receiver::lastRawLength() == 0) {
      return EnqueueResult::kNoLearnedSignal;
    }
  } else if (!ir_storage::exists(name)) {
    return EnqueueResult::kNotFound;
  }
  if (count < 1) count = 1;
  if (count > kMaxCount) count = kMaxCount;

  send_name = name;
  send_source = source;
  send_pending = true;
  send_total = count;
  send_remaining = count;
  send_due_ms = millis() + kSendAfterEnqueueMs;
  result_known = false;
  Serial.printf("[%s] ir send %s: queued x%u\n", send_source, displayName(),
                static_cast<unsigned>(count));
  return EnqueueResult::kQueued;
}

void poll() {
  if (!send_pending || static_cast<int32_t>(millis() - send_due_ms) < 0) {
    return;
  }
  const bool sent = send_name.isEmpty()
                        ? ir_transmitter::sendLast()
                        : ir_transmitter::sendNamed(send_name);
  Serial.printf("[%s] ir send %s: %u/%u %s\n", send_source, displayName(),
                static_cast<unsigned>(send_total - send_remaining + 1),
                static_cast<unsigned>(send_total), sent ? "sent" : "failed");
  --send_remaining;
  if (!sent || send_remaining == 0) {
    send_pending = false;
    send_remaining = 0;
    last_ok = sent;
    result_known = true;
    send_name = "";
  } else {
    send_due_ms = millis() + kRepeatIntervalMs;
  }
}

bool pending() { return send_pending; }
uint8_t remaining() { return send_remaining; }
bool resultKnown() { return result_known; }
bool lastOk() { return last_ok; }

}  // namespace ir_send_queue
