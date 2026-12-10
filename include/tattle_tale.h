#pragma once
#include "app_state.h"
#include "wifi_frame.h"
namespace TattleTale {
bool start(AppState& state, const char* bssid, const char* client, uint32_t seconds, bool reconnectWatch);
void poll(AppState& state);
void cancel(AppState& state, const char* reason);
void received(AppState& state, const WifiFrame::Info& info, uint32_t uptimeMs, const char* utc,
              const char* capture, uint32_t packet, bool hasLocation, double latitude, double longitude);
}  // namespace TattleTale
