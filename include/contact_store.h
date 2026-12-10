#pragma once
#include "app_state.h"

namespace ContactStore {
int observe(AppState& state, ContactProtocol protocol, bool isClient,
            const char* name, const char* address, const char* parentBssid,
            int rssi, uint8_t channel, WifiSecurity security);
}  // namespace ContactStore
