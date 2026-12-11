#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct CydBleObservation {
  uint8_t address[6] = {};
  char name[33] = {};
  int8_t rssi = -127;
};

class CydBleObservations {
 public:
  static constexpr size_t kCapacity = 32;

  void clear() { count_ = dropped_ = 0; }

  void observe(const uint8_t address[6], int rssi, const uint8_t* payload, size_t length) {
    size_t index = 0;
    while (index < count_ && memcmp(entries_[index].address, address, 6)) ++index;
    if (index == count_) {
      if (count_ == kCapacity) { ++dropped_; return; }
      entries_[index] = CydBleObservation{};
      memcpy(entries_[index].address, address, 6);
      ++count_;
    }
    CydBleObservation& entry = entries_[index];
    entry.rssi = rssi < -127 ? -127 : rssi > 0 ? 0 : rssi;
    if (!payload) return;
    for (size_t offset = 0; offset < length;) {
      const size_t fieldLength = payload[offset++];
      if (!fieldLength || fieldLength > length - offset) break;
      const uint8_t type = payload[offset];
      if ((type == 0x09 || (type == 0x08 && !entry.name[0])) && fieldLength > 1) {
        const size_t nameLength = fieldLength - 1 < sizeof(entry.name) - 1 ?
                                  fieldLength - 1 : sizeof(entry.name) - 1;
        memcpy(entry.name, payload + offset + 1, nameLength);
        entry.name[nameLength] = 0;
      }
      offset += fieldLength;
    }
  }

  size_t size() const { return count_; }
  uint32_t dropped() const { return dropped_; }
  const CydBleObservation& operator[](size_t index) const { return entries_[index]; }

 private:
  CydBleObservation entries_[kCapacity] = {};
  size_t count_ = 0;
  uint32_t dropped_ = 0;
};
