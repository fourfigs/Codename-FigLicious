#pragma once

#include <stddef.h>
#include <stdint.h>

struct OuiAlertRule {
  uint8_t prefix[3];
  const char* label;
};

inline const char* matchOuiAlert(const char* address, const OuiAlertRule* rules, size_t count) {
  if (!address || !rules) return nullptr;
  uint8_t bytes[6] = {};
  for (size_t i = 0; i < 6; ++i) {
    for (size_t digit = 0; digit < 2; ++digit) {
      const char c = *address++;
      if (!c) return nullptr;
      const int value = c >= '0' && c <= '9' ? c - '0' :
                        c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                        c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (value < 0) return nullptr;
      bytes[i] = static_cast<uint8_t>((bytes[i] << 4) | value);
    }
    if (i < 5 && *address++ != ':') return nullptr;
  }
  if (*address) return nullptr;
  if (bytes[0] & 0x03) return nullptr;
  for (size_t i = 0; i < count; ++i)
    if (bytes[0] == rules[i].prefix[0] && bytes[1] == rules[i].prefix[1] &&
        bytes[2] == rules[i].prefix[2]) return rules[i].label;
  return nullptr;
}
