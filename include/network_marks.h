#pragma once

#include <ctype.h>
#include <stddef.h>
#include <string.h>

// Normalized OUI list: six hex digits per entry, separated by commas.
inline bool watchedOui(const char* address, const char* list) {
  if (!address || !list || strlen(address) < 8) return false;
  char prefix[7] = {};
  size_t used = 0;
  for (const char* p = address; *p && used < 6; ++p)
    if (isxdigit(static_cast<unsigned char>(*p))) prefix[used++] = static_cast<char>(toupper(*p));
  if (used != 6) return false;
  while (*list) {
    if (!strncmp(list, prefix, 6) && (list[6] == ',' || list[6] == 0)) return true;
    const char* next = strchr(list, ',');
    if (!next) break;
    list = next + 1;
  }
  return false;
}

inline bool favoriteKey(const char* address, char key[14]) {
  if (!address || strlen(address) != 17) return false;
  key[0] = 'f';
  size_t used = 1;
  for (const char* p = address; *p; ++p) {
    if (*p == ':') continue;
    if (!isxdigit(static_cast<unsigned char>(*p)) || used >= 13) return false;
    key[used++] = static_cast<char>(toupper(*p));
  }
  key[used] = 0;
  return used == 13;
}
