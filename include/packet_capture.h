#pragma once

#include "app_state.h"

namespace PacketCapture {
void publishGps(const GpsState& gps);
void poll(AppState& state);
void stop(AppState& state);
void retryStorage(AppState& state);
}  // namespace PacketCapture
