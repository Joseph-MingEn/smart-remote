#pragma once

namespace mqtt_client {

// Call after api_server::begin(); MQTT rides on the Wi-Fi link it manages.
void begin();
void poll();

}  // namespace mqtt_client
