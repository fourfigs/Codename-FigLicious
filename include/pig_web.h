#pragma once
#include "app_state.h"

namespace PigWeb {
void begin(AppState& state, void (*action)(UiAction));
void toggle(AppState& state);
void poll(AppState& state);
bool connecting();
}  // namespace PigWeb
