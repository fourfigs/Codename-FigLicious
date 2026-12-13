#pragma once

#include <Arduino.h>
#include <SPI.h>
#include "app_state.h"
#include "board_pins.h"

class WardriverUI {
 public:
  bool begin(SPIClass& spi, const BoardPins& pins);
  bool displayDetected() const { return displayDetected_; }
  // A stage is complete only after its corresponding initializer returns.
  void drawLoading(const AppState& state, uint8_t completedStages);
  bool draw(const AppState& state, bool force = false);
  UiAction handleTouch(uint16_t x, uint16_t y, uint32_t heldMs,
                       const AppState& state);
  void drawCalibrationTarget(uint8_t index, uint8_t total,
                             uint16_t targetX, uint16_t targetY);
  void drawCalibrationError();
  bool selectedWifiTarget(const AppState& state, ContactObservation& contact, char station[18]) const;
  bool selectedDevice(const AppState& state, ContactObservation& contact) const;

 private:
  enum class Tab : uint8_t { Hunt, List, Gps, Stats, Files, Setup };
  enum class Filter : uint8_t { All, Wifi, Ble, Clients, Review };
  enum class Sort : uint8_t { Rssi, Recency, Sightings, Name };
  SPIClass* spi_ = nullptr;
  bool displayDetected_ = false;
  BoardPins pins_{};
  Tab tab_ = Tab::Hunt;
  Filter filter_ = Filter::All;
  Sort sort_ = Sort::Rssi;
  uint8_t contactPage_ = 0;
  uint8_t filePage_ = 0;
  char selectedAddress_[18] = {};
  ContactProtocol selectedProtocol_ = ContactProtocol::Wifi;
  bool selectedClient_ = false, petPanel_ = false;
  bool detail_ = false;
  bool foxhunting_ = false;
  bool reconnectPanel_ = false;
  bool tattlePanel_ = false;
  char reconnectStation_[18] = "00:00:00:00:00:00";
  bool dirty_ = true;
  uint32_t lastDrawMs_ = 0;
  uint32_t frameMs_ = 0;
  struct RadarPoint { int16_t x, y; uint16_t color; };
  RadarPoint radarPoints_[kMaxContacts] = {};
  uint8_t sortedIds_[kMaxContacts] = {}, sortedCount_ = 0;
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
  static constexpr int16_t kStripHeight = 4;
#else
  static constexpr int16_t kStripHeight = 16;
#endif
  uint16_t strip_[480 * kStripHeight] = {};
  int16_t stripY_ = -1;

  void initDisplay();
  void command(uint8_t value);
  void data(uint8_t value);
  void commandData(uint8_t command, const uint8_t* bytes, size_t count);
  void addressWindow(int16_t x, int16_t y, int16_t w, int16_t h);
  void pushPixels(const uint16_t* pixels, size_t count);
  void fillScreen(uint16_t color);
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
  void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
  void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);
  void drawCircle(int16_t cx, int16_t cy, int16_t radius, uint16_t color);
  void fillCircle(int16_t cx, int16_t cy, int16_t radius, uint16_t color);
  void text(int16_t x, int16_t y, const char* value, uint16_t fg,
            uint16_t bg, uint8_t scale = 1, int16_t maxWidth = 460);
  void textCenter(int16_t x, int16_t y, int16_t width, const char* value,
                  uint16_t fg, uint16_t bg, uint8_t scale = 1);
  void button(int16_t x, int16_t y, int16_t w, int16_t h,
              const char* label, uint16_t accent, bool active = false);
  void drawCyberPig(int16_t centerX, int16_t centerY, uint8_t scale);
  void drawCyberFigNewton(int16_t centerX, int16_t centerY, uint8_t scale);
  void drawCyberBackdrop();
  void drawChrome(const AppState& state);
  void drawDock(const AppState& state);
  void drawLabGate(const AppState& state);
  void drawHunt(const AppState& state);
  void drawRadar(const AppState& state);
  void drawList(const AppState& state, bool compact);
  void drawGps(const AppState& state);
  void drawStats(const AppState& state);
  void drawPigotchi(const AppState& state);
  void drawFiles(const AppState& state);
  void drawSetup(const AppState& state);
  void drawDetail(const AppState& state);
  void drawTattle(const AppState& state, const ContactObservation& target);
  void drawLoadingFrame(const AppState& state, uint8_t completedStages);
  void drawFrame(const AppState& state);
  void flushStrip();
  void selectContact(const ContactObservation& contact, bool foxhunt);
  const ContactObservation* selectedContact(const AppState& state) const;
  void cycleReconnectScope(const AppState& state, const ContactObservation& contact);
  uint8_t sortedContacts(const AppState& state, uint8_t* indices) const;
  static void radarPoint(const ContactObservation& contact, int16_t& x, int16_t& y);
  static const char* securityName(WifiSecurity security);
  static const char* glyph(char c);
  static const char* bytesText(uint64_t bytes, char* out, size_t outSize);
};
