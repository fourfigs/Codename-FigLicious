#pragma once
#include "app_state.h"
#include "wifi_frame.h"

namespace ClientFacts {
struct Record {
  uint32_t magic = 0x31464350;
  char bssid[18] = {}, mac[18] = {}, name[65] = {}, ip[16] = {};
  char nameSource[16] = {}, ipSource[16] = {};
  uint32_t observedEpoch = 0, crc = 0;
};
void load(AppState& state, ContactObservation& contact);
void received(AppState& state, const WifiFrame::Info& info, const uint8_t* bytes, size_t length);
bool next(const char* bssid, uint32_t& cursor, Record& record);
}  // namespace ClientFacts
