#pragma once
#include "app_state.h"

enum class DeviceKind : uint8_t { WifiAp = 0, WifiClient = 1, Ble = 2 };

// Versioned local SD journal; this is evidence of sightings, not a tracker ID.
struct SightingRecord {
  uint32_t sequence = 0, session = 0;
  DeviceKind kind = DeviceKind::WifiAp;
  uint8_t trusted = 0;
  char address[18] = {}, name[33] = {}, parentBssid[18] = {};
  uint32_t observations = 0, encounters = 0, sessions = 0, locations = 0;
  uint32_t firstEpoch = 0, lastEpoch = 0;
  int8_t lastRssi = -127, bestRssi = -127;
  uint8_t channel = 0, hasLocation = 0;
  double latitude = 0, longitude = 0;
  double placeLatitude[8] = {}, placeLongitude[8] = {};
  uint8_t placeCount = 0;
  uint32_t crc = 0;
};

namespace SightingHistory {
void begin(AppState& state);
void poll(AppState& state);
void flush(AppState& state);
void observe(AppState& state, ContactObservation& contact);
bool setTrusted(AppState& state, DeviceKind kind, const char* address, bool trusted);
bool next(uint32_t& cursor, SightingRecord& record);
bool needsReview(const SightingRecord& record);
DeviceKind kindOf(const ContactObservation& contact);
}  // namespace SightingHistory
