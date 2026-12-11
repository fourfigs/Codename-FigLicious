#pragma once

#include <stdint.h>

struct PiezoTone { uint16_t frequency = 0; uint16_t durationMs = 0; };

class PiezoFeedback {
 public:
  void configure(bool enabled, bool muted) { enabled_ = enabled; muted_ = muted; }
  bool enabled() const { return enabled_; }
  bool muted() const { return muted_; }
  void setEnabled(bool value) { enabled_ = value; if (!value) clear(); }
  void setMuted(bool value) { muted_ = value; if (value) clear(); }
  void toggleMuted() { setMuted(!muted_); }
  void cue(uint8_t kind) {
    if (!enabled_ || muted_) return;
    clear();
    if (kind == 0) { queue_[0] = {1760, 45}; count_ = 1; }
    else if (kind == 1) { queue_[0] = {1320, 55}; queue_[1] = {1760, 65}; count_ = 2; }
    else { queue_[0] = {880, 90}; queue_[1] = {660, 120}; count_ = 2; }
  }
  bool next(PiezoTone& out) {
    if (!enabled_ || muted_ || index_ >= count_) return false;
    out = queue_[index_++];
    return true;
  }
  void clear() { count_ = index_ = 0; }

 private:
  PiezoTone queue_[2] = {};
  uint8_t count_ = 0, index_ = 0;
  bool enabled_ = true, muted_ = false;
};
