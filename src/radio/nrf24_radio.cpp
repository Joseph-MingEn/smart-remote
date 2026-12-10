#include "nrf24_radio.h"

#include <Arduino.h>
#include <RF24.h>
#include <SPI.h>

#include "pins.h"

namespace {
RF24 radio(NRF_CE_PIN, NRF_CSN_PIN);
bool radio_detected = false;
}  // namespace

namespace nrf24_radio {

bool begin() {
  Serial.println("[NRF24] Initializing SPI...");
  SPI.begin(NRF_SCK_PIN, NRF_MISO_PIN, NRF_MOSI_PIN, NRF_CSN_PIN);
  Serial.println("[NRF24] SPI initialized");

  radio_detected = radio.begin() && radio.isChipConnected();
  if (radio_detected) {
    Serial.println("[NRF24] radio detected");
    return true;
  }

  Serial.println("[ERROR][NRF24] Radio not responding.");
  Serial.println("[ERROR][NRF24] Check 3.3V, GND, CE=17, CSN=5,");
  Serial.println("[ERROR][NRF24] SCK=18, MOSI=23, MISO=19, and 100uF capacitor.");
  return false;
}

bool detected() { return radio_detected; }

RF24& device() { return radio; }

}  // namespace nrf24_radio
