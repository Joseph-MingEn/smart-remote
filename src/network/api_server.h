#pragma once

namespace api_server {

void begin();
void poll();
// True when secrets.h holds a usable Wi-Fi and API key configuration.
bool wifiEnabled();

}  // namespace api_server
