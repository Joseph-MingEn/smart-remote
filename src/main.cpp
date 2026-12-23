#include <Arduino.h>

#include "config.h"
#include "pins.h"
#include "infrared/ir_receiver.h"
#include "infrared/ir_storage.h"
#include "infrared/ir_transmitter.h"
#include "infrared/ir_send_queue.h"
#include "network/api_server.h"
#include "network/mqtt_client.h"
#include "radio/nrf24_radio.h"
#include "radio/xiaomi_lightbar.h"

namespace {
char command[64] = {};
size_t command_length = 0;

void initializeRadioAndLightbar() {
  if (nrf24_radio::begin() && xiaomi_lightbar::begin() &&
      LIGHT_REMOTE_SERIAL != 0 && !xiaomi_lightbar::hasRemoteSerial()) {
    xiaomi_lightbar::setRemoteSerial(LIGHT_REMOTE_SERIAL);
  }
}

void handleCommand() {
  const String line(command);
  if (line == "help") {
    Serial.println("Commands: help, radio status, radio reset, light status,");
    Serial.println("light toggle, light serial 0xABCDEF, light brightness 1..16,");
    Serial.println("light temp warm|neutral|cool");
    Serial.println("ir status, ir learn, ir list, ir save <name>,");
    Serial.println("ir send last|<name>, ir delete <name>");
    Serial.println("ir test nec 0xHEX [repeats=0..2]");
  } else if (line == "ir status") {
    Serial.printf("[IR-RX] Captures: %lu (GPIO%d)\n",
                  static_cast<unsigned long>(ir_receiver::captureCount()), IR_RX_PIN);
    Serial.printf("[IR-RX] Replayable raw entries: %u\n",
                  ir_receiver::lastRawLength());
    Serial.printf("[IR-RX] Learning: %s\n",
                  ir_receiver::isLearning() ? "armed" : "idle");
    Serial.printf("[IR-STORE] Saved codes: %u/%u\n",
                  static_cast<unsigned>(ir_storage::count()),
                  static_cast<unsigned>(ir_storage::kMaxCodes));
  } else if (line == "ir learn") {
    ir_receiver::armLearning();
  } else if (line == "ir list") {
    ir_storage::printList();
  } else if (line.startsWith("ir save ")) {
    const String name = line.substring(8);
    if (!ir_storage::validName(name)) {
      Serial.println("[ERROR][IR-STORE] Name must be 1..15 lowercase letters, digits or underscore; start with a letter.");
    } else if (ir_receiver::isLearning()) {
      Serial.println("[ERROR][IR-STORE] Still learning. Wait for Replay ready before saving.");
    } else if (ir_receiver::lastRawLength() == 0) {
      Serial.println("[ERROR][IR-STORE] No learned signal. Run ir learn first.");
    } else if (ir_storage::exists(name)) {
      Serial.println("[ERROR][IR-STORE] Name already exists; choose another or delete it explicitly.");
    } else if (!ir_storage::save(name, ir_receiver::lastRawData(),
                                 ir_receiver::lastRawLength())) {
      Serial.println("[ERROR][IR-STORE] Save failed; check storage capacity and 1024-entry limit.");
    }
  } else if (line.startsWith("ir delete ")) {
    const String name = line.substring(10);
    if (!ir_storage::remove(name)) {
      Serial.println("[ERROR][IR-STORE] Delete failed; check name and storage.");
    }
  } else if (line == "ir send last") {
    ir_transmitter::sendLast();
  } else if (line.startsWith("ir test nec 0x")) {
    const String args = line.substring(14);
    const int separator = args.indexOf(' ');
    const String hex = separator < 0 ? args : args.substring(0, separator);
    const String repeat_text = separator < 0 ? "0" : args.substring(separator + 1);
    char* end = nullptr;
    const unsigned long data = strtoul(hex.c_str(), &end, 16);
    if (hex.isEmpty() || hex.length() > 8 || *end != '\0' ||
        (repeat_text != "0" && repeat_text != "1" && repeat_text != "2")) {
      Serial.println("[ERROR][IR-TX] Use ir test nec 0xHEX [repeats=0..2].");
    } else {
      ir_transmitter::sendNecDiagnostic(static_cast<uint32_t>(data),
                                        static_cast<uint16_t>(repeat_text.toInt()));
    }
  } else if (line.startsWith("ir send ")) {
    const String name = line.substring(8);
    ir_transmitter::sendNamed(name);
  } else if (line == "radio status") {
    Serial.printf("[NRF24] %s\n", nrf24_radio::device().isChipConnected()
                                     ? "radio detected" : "radio not responding");
  } else if (line == "radio reset") {
    initializeRadioAndLightbar();
  } else if (line == "light status") {
    Serial.printf("[LIGHT] RX packets: %lu raw, %lu valid\n",
                  static_cast<unsigned long>(xiaomi_lightbar::rawPacketCount()),
                  static_cast<unsigned long>(xiaomi_lightbar::validPacketCount()));
    if (xiaomi_lightbar::hasRemoteSerial()) {
      Serial.printf("[LIGHT] Remote ID: 0x%06lX\n",
                    static_cast<unsigned long>(xiaomi_lightbar::remoteSerial()));
    } else {
      Serial.println("[LIGHT] No remote ID yet. Press/turn the original knob.");
    }
  } else if (line == "light toggle") {
    if (!xiaomi_lightbar::hasRemoteSerial()) {
      Serial.println("[ERROR][LIGHT] No remote ID. Press/turn the original knob first.");
    } else {
      xiaomi_lightbar::toggle();
    }
  } else if (line.startsWith("light brightness ")) {
    const String value = line.substring(17);
    char* end = nullptr;
    const long level = strtol(value.c_str(), &end, 10);
    if (value.isEmpty() || *end != '\0' || level < 1 || level > 16) {
      Serial.println("[ERROR][LIGHT] Brightness must be 1..16.");
    } else if (!xiaomi_lightbar::hasRemoteSerial()) {
      Serial.println("[ERROR][LIGHT] No remote ID. Press/turn the original knob first.");
    } else {
      xiaomi_lightbar::brightness(static_cast<uint8_t>(level));
    }
  } else if (line.startsWith("light temp ")) {
    int step = -1;
    if (line == "light temp warm") step = 0;
    if (line == "light temp neutral") step = 8;
    if (line == "light temp cool") step = 15;
    if (step < 0) {
      Serial.println("[ERROR][LIGHT] Use light temp warm|neutral|cool.");
    } else if (!xiaomi_lightbar::hasRemoteSerial()) {
      Serial.println("[ERROR][LIGHT] No remote ID. Press/turn the original knob first.");
    } else {
      xiaomi_lightbar::temperature(static_cast<uint8_t>(step));
    }
  } else if (line.startsWith("light serial 0x")) {
    const String value = line.substring(15);
    char* end = nullptr;
    const unsigned long serial = strtoul(value.c_str(), &end, 16);
    if (value.isEmpty() || *end != '\0' || !xiaomi_lightbar::setRemoteSerial(serial)) {
      Serial.println("[ERROR][LIGHT] Use a 24-bit ID, e.g. light serial 0x123456");
    }
  } else if (line.length()) {
    Serial.println("[ERROR] Unknown command. Type help.");
  }
}

void pollSerial() {
  while (Serial.available()) {
    const char ch = static_cast<char>(Serial.read());
    if (ch == '\r' || ch == '\n') {
      if (command_length) {
        command[command_length] = '\0';
        handleCommand();
        command_length = 0;
      }
    } else if (command_length < sizeof(command) - 1) {
      command[command_length++] = ch;
    } else {
      command_length = 0;
      Serial.println("[ERROR] Command too long.");
    }
  }
}
}  // namespace

void setup() {
  Serial.begin(SERIAL_BAUD_RATE);
  delay(1000);
  Serial.println("[BOOT] Smart Remote v0.6");
  Serial.println("SMART REMOTE BOOT OK");
  initializeRadioAndLightbar();
  ir_receiver::begin();
  ir_storage::begin();
  ir_transmitter::begin();
  api_server::begin();
  mqtt_client::begin();
}

void loop() {
  pollSerial();
  xiaomi_lightbar::poll();
  ir_receiver::poll();
  api_server::poll();
  mqtt_client::poll();
  // Fire queued IR repeats outside HTTP and MQTT callbacks.
  ir_send_queue::poll();
  static unsigned long last_heartbeat_ms = 0;
  const unsigned long now_ms = millis();
  if (now_ms - last_heartbeat_ms >= 2000) {
    last_heartbeat_ms = now_ms;
    Serial.println("[BOOT] heartbeat");
  }
}
