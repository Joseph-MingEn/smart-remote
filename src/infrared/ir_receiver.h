#pragma once

#include <stdint.h>

namespace ir_receiver {

void begin();
void poll();
uint32_t captureCount();
const uint16_t* lastRawData();
uint16_t lastRawLength();
void armLearning();
bool isLearning();
void pause();
void resume();

}  // namespace ir_receiver
