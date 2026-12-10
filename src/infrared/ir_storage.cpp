#include "ir_storage.h"

#include <Preferences.h>
#include <nvs.h>

namespace {
constexpr char kNamespace[] = "ir_codes";
constexpr uint32_t kMagic = 0x31524953;  // "SIR1" on this ESP32.
constexpr uint16_t kVersion = 1;
constexpr uint16_t kCarrierKHz = 38;
bool storage_ready = false;

struct StoredHeader {
  uint32_t magic;
  uint16_t version;
  uint16_t carrier_khz;
  uint16_t raw_length;
  uint16_t reserved;
  uint32_t checksum;
};
static_assert(sizeof(StoredHeader) == 16, "Unexpected IR storage header size");

uint32_t checksum(const uint8_t* data, size_t length) {
  uint32_t hash = 2166136261UL;
  for (size_t i = 0; i < length; ++i) {
    hash ^= data[i];
    hash *= 16777619UL;
  }
  return hash;
}

size_t storedCodeCount() {
  size_t total = 0;
  nvs_iterator_t iterator = nvs_entry_find("nvs", kNamespace, NVS_TYPE_BLOB);
  while (iterator != nullptr) {
    ++total;
    iterator = nvs_entry_next(iterator);
  }
  return total;
}
}  // namespace

namespace ir_storage {

bool begin() {
  Preferences preferences;
  storage_ready = preferences.begin(kNamespace, false);
  if (storage_ready) preferences.end();
  Serial.printf("[IR-STORE] %s (%u/%u codes)\n",
                storage_ready ? "Ready" : "Unavailable",
                static_cast<unsigned>(storage_ready ? storedCodeCount() : 0),
                static_cast<unsigned>(kMaxCodes));
  return storage_ready;
}

bool ready() { return storage_ready; }

bool validName(const String& name) {
  if (name.isEmpty() || name.length() > 15) return false;
  if (name == "last") return false;  // Reserved for the RAM-only capture.
  if (name[0] < 'a' || name[0] > 'z') return false;
  for (size_t i = 1; i < name.length(); ++i) {
    const char ch = name[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
          ch == '_')) return false;
  }
  return true;
}

bool exists(const String& name) {
  if (!storage_ready || !validName(name)) return false;
  Preferences preferences;
  if (!preferences.begin(kNamespace, true)) return false;
  const bool found = preferences.getBytesLength(name.c_str()) > 0;
  preferences.end();
  return found;
}

bool save(const String& name, const uint16_t* raw, uint16_t length) {
  if (!storage_ready || !validName(name) || raw == nullptr || length == 0 ||
      length > kMaxRawEntries) return false;
  if (storedCodeCount() >= kMaxCodes || exists(name)) return false;

  const size_t raw_bytes = static_cast<size_t>(length) * sizeof(uint16_t);
  const size_t blob_bytes = sizeof(StoredHeader) + raw_bytes;
  uint8_t* blob = static_cast<uint8_t*>(malloc(blob_bytes));
  if (blob == nullptr) return false;
  StoredHeader header = {kMagic, kVersion, kCarrierKHz, length, 0,
                         checksum(reinterpret_cast<const uint8_t*>(raw),
                                  raw_bytes)};
  memcpy(blob, &header, sizeof(header));
  memcpy(blob + sizeof(header), raw, raw_bytes);

  Preferences preferences;
  bool saved = false;
  if (preferences.begin(kNamespace, false)) {
    // A single NVS blob write avoids a separate index that could become stale.
    saved = preferences.putBytes(name.c_str(), blob, blob_bytes) == blob_bytes;
    preferences.end();
  }
  free(blob);
  if (saved) Serial.printf("[IR-STORE] Saved %s (%u entries)\n",
                           name.c_str(), length);
  return saved;
}

bool load(const String& name, uint16_t*& raw, uint16_t& length) {
  raw = nullptr;
  length = 0;
  if (!storage_ready || !validName(name)) return false;
  Preferences preferences;
  if (!preferences.begin(kNamespace, true)) return false;
  const size_t blob_bytes = preferences.getBytesLength(name.c_str());
  if (blob_bytes < sizeof(StoredHeader) ||
      blob_bytes > sizeof(StoredHeader) + kMaxRawEntries * sizeof(uint16_t)) {
    preferences.end();
    return false;
  }
  uint8_t* blob = static_cast<uint8_t*>(malloc(blob_bytes));
  if (blob == nullptr) {
    preferences.end();
    return false;
  }
  const bool read_ok =
      preferences.getBytes(name.c_str(), blob, blob_bytes) == blob_bytes;
  preferences.end();
  if (!read_ok) {
    free(blob);
    return false;
  }

  StoredHeader header;
  memcpy(&header, blob, sizeof(header));
  const size_t raw_bytes = static_cast<size_t>(header.raw_length) *
                           sizeof(uint16_t);
  const bool valid = header.magic == kMagic && header.version == kVersion &&
                     header.carrier_khz == kCarrierKHz &&
                     header.raw_length > 0 &&
                     header.raw_length <= kMaxRawEntries &&
                     blob_bytes == sizeof(header) + raw_bytes &&
                     header.checksum ==
                         checksum(blob + sizeof(header), raw_bytes);
  if (!valid) {
    free(blob);
    Serial.printf("[ERROR][IR-STORE] Invalid saved code: %s\n", name.c_str());
    return false;
  }
  raw = static_cast<uint16_t*>(malloc(raw_bytes));
  if (raw == nullptr) {
    free(blob);
    return false;
  }
  memcpy(raw, blob + sizeof(header), raw_bytes);
  length = header.raw_length;
  free(blob);
  return true;
}

bool remove(const String& name) {
  if (!storage_ready || !validName(name)) return false;
  Preferences preferences;
  if (!preferences.begin(kNamespace, false)) return false;
  const bool removed = preferences.remove(name.c_str());
  preferences.end();
  if (removed) Serial.printf("[IR-STORE] Deleted %s\n", name.c_str());
  return removed;
}

size_t count() { return storage_ready ? storedCodeCount() : 0; }

String namesJson() {
  String result = "[";
  if (storage_ready) {
    nvs_iterator_t iterator = nvs_entry_find("nvs", kNamespace, NVS_TYPE_BLOB);
    while (iterator != nullptr) {
      nvs_entry_info_t info;
      nvs_entry_info(iterator, &info);
      if (result.length() > 1) result += ',';
      result += '"';
      result += info.key;
      result += '"';
      iterator = nvs_entry_next(iterator);
    }
  }
  result += ']';
  return result;
}

void printList() {
  Serial.printf("[IR-STORE] Saved codes: %u/%u\n",
                static_cast<unsigned>(count()),
                static_cast<unsigned>(kMaxCodes));
  if (!storage_ready) return;
  nvs_iterator_t iterator = nvs_entry_find("nvs", kNamespace, NVS_TYPE_BLOB);
  while (iterator != nullptr) {
    nvs_entry_info_t info;
    nvs_entry_info(iterator, &info);
    Serial.printf("[IR-STORE] %s\n", info.key);
    iterator = nvs_entry_next(iterator);
  }
}

}  // namespace ir_storage
