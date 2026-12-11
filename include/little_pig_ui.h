#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "app_state.h"
#include "board_pins.h"

class LittlePigUI {
 public:
  enum class Page : uint8_t { Pigotchi, Wifi24, Wifi5, Ble, Gps, Storage, Settings };

  bool begin(TwoWire& wire, const BoardPins& pins);
  bool draw(const AppState& state, bool force = false);
  bool displayDetected() const { return detected_; }
  void nextPage();
  void openSettings() { page_ = Page::Settings; dirty_ = true; }
  Page page() const { return page_; }

 private:
  static constexpr uint8_t kAddress = 0x3c;
  TwoWire* wire_ = nullptr;
  bool detected_ = false, dirty_ = true;
  Page page_ = Page::Pigotchi;
  uint32_t lastDrawMs_ = 0;
  uint8_t buffer_[128 * 8] = {};

  void command(uint8_t value);
  void clear();
  void pixel(int16_t x, int16_t y, bool on = true);
  void rect(int16_t x, int16_t y, int16_t w, int16_t h);
  void text(int16_t x, int16_t y, const char* value, uint8_t scale = 1);
  void pig(int16_t x, int16_t y);
  void flush();
  void chrome(const char* title, const AppState& state);
};
