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
  uint8_t address() const { return address_; }
  uint8_t lastI2cError() const { return lastI2cError_; }
  void nextPage();
  void nextSetupPage() { page_ = page_ == Page::Wifi24 ? Page::Pigotchi : Page::Wifi24; dirty_ = true; }
  void openSettings() { page_ = Page::Settings; setting_ = 0; dirty_ = true; }
  void nextSetting() { setting_ = (setting_ + 1) % 3; dirty_ = true; }
  uint8_t setting() const { return setting_; }
  Page page() const { return page_; }

 private:
  TwoWire* wire_ = nullptr;
  uint8_t address_ = 0, setting_ = 0, lastI2cError_ = 0;
  bool detected_ = false, dirty_ = true, busStarted_ = false;
  Page page_ = Page::Pigotchi;
  uint32_t lastDrawMs_ = 0;
  uint8_t buffer_[128 * 8] = {};

  bool command(uint8_t value);
  void clear();
  void pixel(int16_t x, int16_t y, bool on = true);
  void rect(int16_t x, int16_t y, int16_t w, int16_t h);
  void text(int16_t x, int16_t y, const char* value, uint8_t scale = 1);
  void pig(int16_t x, int16_t y);
  bool flush();
  void chrome(const char* title, const AppState& state);
};
