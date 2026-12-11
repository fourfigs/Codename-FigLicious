#pragma once
#include <stdint.h>

class ActiveProbeTiming {
 public:
  void begin(bool handshake, uint32_t now) {
    handshake_ = handshake; started_ = now; lastAttempt_ = now - kAttemptSpacingMs;
    attempts_ = 0; active_ = true;
  }
  bool attemptDue(uint32_t now) const {
    return active_ && attempts_ < (handshake_ ? 3 : 2) && now - lastAttempt_ >= kAttemptSpacingMs;
  }
  void attempted(uint32_t now) { lastAttempt_ = now; ++attempts_; }
  bool expired(uint32_t now) const { return active_ && now - started_ >= (handshake_ ? 16000U : 10000U); }
  uint8_t attempts() const { return attempts_; }
  void stop() { active_ = false; }
  static constexpr uint32_t kAttemptSpacingMs = 4000;
 private:
  uint32_t started_ = 0, lastAttempt_ = 0;
  uint8_t attempts_ = 0;
  bool handshake_ = false, active_ = false;
};
