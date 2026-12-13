#pragma once

#include "app_state.h"

namespace BleWebBridge {
bool enable(AppState& state);
bool disable(AppState& state);
void poll(AppState& state);
}
