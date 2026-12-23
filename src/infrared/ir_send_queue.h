#pragma once

#include <Arduino.h>

// Deferred IR replay shared by HTTP and MQTT. Callers only enqueue; the main
// loop fires each repeat from poll(), outside any network callback, because
// IR timing is sensitive to work performed inside request handlers.
namespace ir_send_queue {

constexpr uint8_t kMaxCount = 6;

enum class EnqueueResult : uint8_t {
  kQueued,
  kBusy,
  kNotFound,
  kNoLearnedSignal,
};

// An empty name replays the RAM-only last learned signal. `source` is a
// string literal used as the log prefix, e.g. "API" or "MQTT".
EnqueueResult enqueue(const String& name, uint8_t count, const char* source);
void poll();

bool pending();
uint8_t remaining();
bool resultKnown();
bool lastOk();

}  // namespace ir_send_queue
