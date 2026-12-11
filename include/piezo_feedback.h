#pragma once

#include <stdint.h>

struct PiezoTone { uint16_t frequency = 0; uint16_t durationMs = 0; };
enum class PiezoCue : uint8_t { Button, Boot, Network, WebVisit, Error, OuiAlert };

class PiezoFeedback {
 public:
  void configure(bool enabled, bool muted) { enabled_ = enabled; muted_ = muted; }
  bool enabled() const { return enabled_; }
  bool muted() const { return muted_; }
  void setEnabled(bool value) { enabled_ = value; if (!value) clear(); }
  void setMuted(bool value) { muted_ = value; if (value) clear(); }
  void toggleMuted() { setMuted(!muted_); }
  void cue(PiezoCue kind) {
    if (!enabled_ || muted_) return;
    if (index_ < count_ && static_cast<uint8_t>(kind) < static_cast<uint8_t>(current_)) return;
    clear();
    current_ = kind;
    switch (kind) {
      case PiezoCue::Button: queue_[0] = {1760, 45}; count_ = 1; break;
      case PiezoCue::Boot:
        queue_[0] = {660, 90}; queue_[1] = {880, 90}; queue_[2] = {1320, 130}; count_ = 3; break;
      case PiezoCue::Network: queue_[0] = {1568, 100}; count_ = 1; break;
      case PiezoCue::WebVisit:
        queue_[0] = {1319, 110}; queue_[1] = {988, 180}; count_ = 2; break;
      case PiezoCue::Error:
        queue_[0] = {660, 120}; queue_[1] = {440, 180}; count_ = 2; break;
      case PiezoCue::OuiAlert:
        queue_[0] = {320, 100}; queue_[1] = {440, 100}; queue_[2] = {600, 120};
        queue_[3] = {760, 150}; queue_[4] = {600, 120}; queue_[5] = {440, 120};
        queue_[6] = {300, 240}; count_ = 7; break;
    }
  }
  bool next(PiezoTone& out) {
    if (!enabled_ || muted_ || index_ >= count_) return false;
    out = queue_[index_++];
    return true;
  }
  void clear() { count_ = index_ = 0; }

 private:
  PiezoTone queue_[7] = {};
  PiezoCue current_ = PiezoCue::Button;
  uint8_t count_ = 0, index_ = 0;
  bool enabled_ = true, muted_ = false;
};
