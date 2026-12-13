#include "little_pig_ui.h"

#include <stdio.h>
#include <string.h>

namespace {
// Compact 3x5 uppercase font. Each group of three bits is one row.
uint16_t glyph(char c) {
  if (c >= 'a' && c <= 'z') c -= 32;
  switch (c) {
    case 'A': return 0x5F7D; case 'B': return 0x6B6E; case 'C': return 0x7924;
    case 'D': return 0x6B6E; case 'E': return 0x79E7; case 'F': return 0x79E4;
    case 'G': return 0x79AD; case 'H': return 0x5BED; case 'I': return 0x7497;
    case 'J': return 0x249A; case 'K': return 0x5D6D; case 'L': return 0x4927;
    case 'M': return 0x5FED; case 'N': return 0x5FED; case 'O': return 0x7B6F;
    case 'P': return 0x7BE4; case 'Q': return 0x7B7B; case 'R': return 0x7BED;
    case 'S': return 0x79CF; case 'T': return 0x7492; case 'U': return 0x5B6F;
    case 'V': return 0x5B6A; case 'W': return 0x5B7F; case 'X': return 0x5AAD;
    case 'Y': return 0x5A92; case 'Z': return 0x7247;
    case '0': return 0x7B6F; case '1': return 0x3497; case '2': return 0x73E7;
    case '3': return 0x73CF; case '4': return 0x5BC9; case '5': return 0x79CF;
    case '6': return 0x79EF; case '7': return 0x7249; case '8': return 0x7BEF;
    case '9': return 0x7BCF; case '-': return 0x01C0; case '_': return 0x0007;
    case '.': return 0x0002; case ':': return 0x0410; case '/': return 0x1248;
    case '+': return 0x05D0; case '%': return 0x52A5; case '?': return 0x72C2;
    case '!': return 0x2492; case '(': return 0x2911; case ')': return 0x4494;
    case '>': return 0x4494;
    default: return 0;
  }
}
}

bool LittlePigUI::begin(TwoWire& wire, const BoardPins& pins) {
  wire_ = &wire;
  detected_ = false;
  address_ = 0;
  lastI2cError_ = 0;
  if (busStarted_) { wire_->end(); busStarted_ = false; }
  // A warm reset can leave a display halfway through an I2C byte. Release
  // the bus with open-drain clock pulses before probing it again.
  pinMode(pins.oledSda, INPUT_PULLUP);
  pinMode(pins.oledScl, INPUT_PULLUP);
  delayMicroseconds(5);
  if (digitalRead(pins.oledSda) == LOW) {
    for (uint8_t i = 0; i < 9 && digitalRead(pins.oledSda) == LOW; ++i) {
      digitalWrite(pins.oledScl, LOW); pinMode(pins.oledScl, OUTPUT);
      delayMicroseconds(5);
      pinMode(pins.oledScl, INPUT_PULLUP); delayMicroseconds(5);
    }
    digitalWrite(pins.oledSda, LOW); pinMode(pins.oledSda, OUTPUT);
    delayMicroseconds(5);
    pinMode(pins.oledScl, INPUT_PULLUP); delayMicroseconds(5);
    pinMode(pins.oledSda, INPUT_PULLUP); delayMicroseconds(5);
  }
  if (!wire_->begin(pins.oledSda, pins.oledScl, 100000)) { lastI2cError_ = 255; wire_ = nullptr; return false; }
  busStarted_ = true;
  wire_->setTimeOut(30);
  for (uint8_t address = 0x3c; address <= 0x3d && !detected_; ++address) {
    for (uint8_t attempt = 0; attempt < 3 && !detected_; ++attempt) {
      wire_->beginTransmission(address);
      lastI2cError_ = wire_->endTransmission();
      detected_ = lastI2cError_ == 0;
      if (detected_) address_ = address;
      else delay(10);
    }
  }
  if (!detected_) { wire_ = nullptr; return false; }
  const uint8_t init[] = {0xae,0xd5,0x80,0xa8,0x3f,0xd3,0x00,0x40,0x8d,0x14,
                          0x20,0x02,0xa1,0xc8,0xda,0x12,0x81,0x8f,0xd9,0xf1,
                          0xdb,0x40,0xa4,0xa6,0xaf};
  for (uint8_t value : init) if (!command(value)) { detected_ = false; wire_ = nullptr; return false; }
  clear();
  if (!flush()) { detected_ = false; wire_ = nullptr; return false; }
  dirty_ = true;
  return true;
}

bool LittlePigUI::command(uint8_t value) {
  if (!wire_) return false;
  wire_->beginTransmission(address_); wire_->write(0x00); wire_->write(value);
  lastI2cError_ = wire_->endTransmission();
  return lastI2cError_ == 0;
}
void LittlePigUI::clear() { memset(buffer_, 0, sizeof(buffer_)); }
void LittlePigUI::pixel(int16_t x, int16_t y, bool on) {
  if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
  const uint16_t at = x + (y >> 3) * 128; const uint8_t mask = 1U << (y & 7);
  if (on) buffer_[at] |= mask; else buffer_[at] &= ~mask;
}
void LittlePigUI::rect(int16_t x, int16_t y, int16_t w, int16_t h) {
  for (int16_t i = 0; i < w; ++i) { pixel(x + i, y); pixel(x + i, y + h - 1); }
  for (int16_t i = 0; i < h; ++i) { pixel(x, y + i); pixel(x + w - 1, y + i); }
}
void LittlePigUI::text(int16_t x, int16_t y, const char* value, uint8_t scale) {
  for (; value && *value && x < 128; ++value, x += 4 * scale) {
    const uint16_t bits = glyph(*value);
    for (uint8_t row = 0; row < 5; ++row) for (uint8_t col = 0; col < 3; ++col)
      if (bits & (1U << ((4 - row) * 3 + (2 - col))))
        for (uint8_t yy = 0; yy < scale; ++yy) for (uint8_t xx = 0; xx < scale; ++xx) pixel(x + col * scale + xx, y + row * scale + yy);
  }
}
void LittlePigUI::pig(int16_t x, int16_t y) {
  rect(x + 2, y + 3, 20, 15); rect(x, y, 6, 7); rect(x + 18, y, 6, 7);
  rect(x + 7, y + 10, 10, 6); pixel(x + 7, y + 7); pixel(x + 16, y + 7);
  pixel(x + 10, y + 12); pixel(x + 14, y + 12);
}
bool LittlePigUI::flush() {
  if (!wire_) return false;
  for (uint8_t page = 0; page < 8; ++page) {
    if (!command(0xb0 | page) || !command(0x00) || !command(0x10)) return false;
    for (uint8_t x = 0; x < 128; x += 16) {
      wire_->beginTransmission(address_); wire_->write(0x40);
      for (uint8_t i = 0; i < 16; ++i) wire_->write(buffer_[page * 128 + x + i]);
      lastI2cError_ = wire_->endTransmission();
      if (lastI2cError_ != 0) return false;
    }
  }
  return true;
}
void LittlePigUI::chrome(const char* title, const AppState& state) {
  char status[33];
  snprintf(status, sizeof(status), "W:%s WEB:%s BT:%s",
           state.webConnected ? "ON" : state.webProvisioning ? "AP" : "--",
           state.webEnabled ? "ON" : "--",
           state.bluetoothConnected ? "LINK" : state.bluetoothEnabled ? "ON" : "--");
  text(0, 0, status);
  char power[8];
  if (state.batteryAvailable) snprintf(power, sizeof(power), "%u%%", state.batteryPercent);
  else snprintf(power, sizeof(power), "--");
  snprintf(status, sizeof(status), "SD:%s GPS:%s BAT:%s",
           state.sdAvailable ? "OK" : "--", state.gps.hasFix ? "FIX" : "--", power);
  text(0, 8, status);
  text(1, 18, title);
}
void LittlePigUI::nextPage() {
  const uint8_t current = static_cast<uint8_t>(page_);
  page_ = page_ == Page::Settings ? Page::Pigotchi :
      static_cast<Page>((current + 1) % static_cast<uint8_t>(Page::Settings));
  dirty_ = true;
}

bool LittlePigUI::draw(const AppState& state, bool force) {
  if (!detected_) return false;
  if (!force && !dirty_ && millis() - lastDrawMs_ < 250) return true;
  clear();
  char line[32];
  if (state.bluetoothPinVisible) {
    chrome("BLUETOOTH PAIRING", state);
    text(3, 29, "ENTER PIN");
    snprintf(line, sizeof(line), "%06lu", static_cast<unsigned long>(state.bluetoothPasskey));
    text(3, 42, line, 2);
  } else if (state.ouiAlertUntilMs && static_cast<int32_t>(state.ouiAlertUntilMs - millis()) > 0) {
    chrome("OUI MATCH", state);
    text(3, 30, state.ouiAlertLabel);
    text(3, 48, "VENDOR HINT ONLY");
  } else if (state.noticeUntilMs && static_cast<int32_t>(state.noticeUntilMs - millis()) > 0) {
    chrome("NOTICE", state); text(2, 30, state.notice);
  } else if (!state.labAcknowledged) {
    if (page_ == Page::Wifi24) {
      chrome("WIFI SETUP", state);
      text(2, 25, "JOIN FIGLICIOUS");
      text(2, 35, "FIGNEWTONS-SETUP");
      text(2, 45, "OPEN 192.168.4.1");
      text(2, 55, "PRESS: LAB SCREEN");
    } else {
      chrome("AUTHORIZED USE", state);
      text(2, 25, "FOR LAB USE ONLY");
      text(2, 36, state.labCheckboxChecked ? "HOLD AGAIN: CONFIRM" : "HOLD 1S: REVIEW");
      text(2, 48, "PRESS: WIFI SETUP");
    }
  } else if (page_ == Page::Pigotchi) {
    chrome("PIGOTCHI", state); pig(4, 27); text(34, 28, state.pigMood, 2);
    snprintf(line, sizeof(line), "LV %u  KNOWN %lu", state.pigLevel, static_cast<unsigned long>(state.knownDevices)); text(3, 49, line);
  } else if (page_ == Page::Wifi24 || page_ == Page::Wifi5) {
    const bool five = page_ == Page::Wifi5; chrome(five ? "WIFI 5 GHZ" : "WIFI 2.4 GHZ", state);
    uint16_t count = 0; int best = -127; const char* name = "NONE";
    for (uint8_t i = 0; i < state.contactCount; ++i) { const auto& c = state.contacts[i]; if (c.protocol != ContactProtocol::Wifi || c.isClient || (c.channel > 14) != five) continue; ++count; if (c.rssiDbm > best) { best = c.rssiDbm; name = c.name[0] ? c.name : "HIDDEN"; } }
    snprintf(line, sizeof(line), "APS %u  BEST %d DBM", count, best); text(2, 24, line); text(2, 35, name); snprintf(line, sizeof(line), "CH %u  SCANS %lu", state.lastRxChannel, static_cast<unsigned long>(state.scanCount)); text(2, 49, line);
  } else if (page_ == Page::Ble) {
    chrome("BLE DISCOVERY", state); uint16_t count = 0; int best = -127;
    for (uint8_t i = 0; i < state.contactCount; ++i) if (state.contacts[i].protocol == ContactProtocol::Ble) { ++count; if (state.contacts[i].rssiDbm > best) best = state.contacts[i].rssiDbm; }
    snprintf(line, sizeof(line), "DEVICES %u", count); text(2, 25, line, 2); snprintf(line, sizeof(line), "BEST %d DBM", best); text(2, 48, line);
  } else if (page_ == Page::Gps) {
    chrome("GPS", state); text(2, 23, state.gps.receiverDetected ? (state.gps.hasFix ? "FIX" : "SEEKING FIX") : "RECEIVER --", 2);
    snprintf(line, sizeof(line), "SATS %u  HDOP %.1F", state.gps.satellites, state.gps.hdop); text(2, 47, line); text(2, 56, state.gps.utcTime[0] ? state.gps.utcTime : "UTC --");
  } else if (page_ == Page::Storage) {
    chrome("SD AND CAPTURE", state); text(2, 23, state.sdAvailable ? (state.logWriteFailed ? "SD WRITE ERROR" : "SD READY") : "SD NOT FOUND", 2);
    snprintf(line, sizeof(line), "FRAMES %lu", static_cast<unsigned long>(state.capturedFrames)); text(2, 47, line); text(2, 56, state.captureActive ? "CAPTURE ACTIVE" : "CAPTURE IDLE");
  } else {
    chrome("SETTINGS", state);
    snprintf(line, sizeof(line), "%c SOUND %s", setting_ == 0 ? '>' : ' ',
             !state.beepEnabled ? "OFF" : state.beepMuted ? "MUTED" : "ON");
    text(2, 27, line);
    snprintf(line, sizeof(line), "%c BLUETOOTH %s", setting_ == 1 ? '>' : ' ',
             state.bluetoothEnabled ? "ON" : "OFF");
    text(2, 37, line);
    text(2, 47, setting_ == 2 ? "> EXIT" : "  EXIT");
    text(2, 57, "SHORT:NEXT HOLD:SET");
  }
  if (!flush()) { detected_ = false; wire_ = nullptr; return false; }
  dirty_ = false; lastDrawMs_ = millis(); return true;
}
