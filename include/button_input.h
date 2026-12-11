#pragma once

#include <stdint.h>

enum class ButtonEvent : uint8_t { None, ShortPress, DoublePress, LongPress, SettingsHold };

class ButtonInput {
 public:
  static constexpr uint32_t kDebounceMs = 30;
  static constexpr uint32_t kDoubleMs = 320;
  static constexpr uint32_t kLongMs = 1000;
  static constexpr uint32_t kSettingsMs = 3000;

  ButtonEvent update(bool rawPressed, uint32_t now) {
    if (rawPressed != raw_) { raw_ = rawPressed; changedAt_ = now; }
    if (raw_ != stable_ && elapsed(now, changedAt_) >= kDebounceMs) {
      stable_ = raw_;
      if (stable_) {
        pressedAt_ = now;
        settingsSent_ = false;
      } else {
        const uint32_t held = elapsed(now, pressedAt_);
        if (settingsSent_) return ButtonEvent::None;
        if (held >= kSettingsMs) return ButtonEvent::SettingsHold;
        if (held >= kLongMs) { shortPending_ = false; return ButtonEvent::LongPress; }
        if (shortPending_ && elapsed(now, firstReleaseAt_) <= kDoubleMs) {
          shortPending_ = false;
          return ButtonEvent::DoublePress;
        }
        shortPending_ = true;
        firstReleaseAt_ = now;
      }
    }
    if (stable_ && !settingsSent_ && elapsed(now, pressedAt_) >= kSettingsMs) {
      settingsSent_ = true;
      shortPending_ = false;
      return ButtonEvent::SettingsHold;
    }
    if (!stable_ && shortPending_ && elapsed(now, firstReleaseAt_) > kDoubleMs) {
      shortPending_ = false;
      return ButtonEvent::ShortPress;
    }
    return ButtonEvent::None;
  }

  bool pressed() const { return stable_; }
  void reset(bool pressed, uint32_t now) {
    raw_ = stable_ = pressed;
    changedAt_ = pressedAt_ = firstReleaseAt_ = now;
    shortPending_ = settingsSent_ = false;
  }

 private:
  static uint32_t elapsed(uint32_t now, uint32_t then) { return now - then; }
  bool raw_ = false, stable_ = false, shortPending_ = false, settingsSent_ = false;
  uint32_t changedAt_ = 0, pressedAt_ = 0, firstReleaseAt_ = 0;
};
