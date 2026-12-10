#pragma once

#include <RF24.h>

namespace nrf24_radio {

bool begin();
bool detected();
RF24& device();

}  // namespace nrf24_radio
