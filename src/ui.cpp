#include "ui.h"
#include "fig_newton_asset.h"
#include "version.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace {
constexpr int16_t kWidth = 480;
constexpr int16_t kHeight = 320;
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
constexpr int16_t kPhysicalWidth = 320, kPhysicalHeight = 240;
#else
constexpr int16_t kPhysicalWidth = kWidth, kPhysicalHeight = kHeight;
#endif
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3); }
constexpr uint16_t C_BG = rgb(12, 6, 23);
constexpr uint16_t C_PANEL = rgb(28, 17, 46);
constexpr uint16_t C_PANEL_DARK = rgb(18, 10, 32);
constexpr uint16_t C_LINE = rgb(71, 36, 92);
constexpr uint16_t C_CYAN = rgb(46, 245, 232);
constexpr uint16_t C_GOLD = rgb(218, 252, 65);
constexpr uint16_t C_PINK = rgb(255, 58, 191);
constexpr uint16_t C_VIOLET = rgb(179, 126, 255);
constexpr uint16_t C_BLUE = rgb(75, 181, 255);
constexpr uint16_t C_GREEN = rgb(177, 255, 99);
constexpr uint16_t C_AMBER = rgb(255, 189, 80);
constexpr uint16_t C_RED = rgb(255, 83, 113);
constexpr uint16_t C_TEXT = rgb(245, 233, 255);
constexpr uint16_t C_MUTED = rgb(171, 151, 190);
constexpr uint16_t C_PIG = rgb(168, 69, 137);
constexpr uint16_t C_SNOUT = rgb(255, 141, 202);
constexpr uint16_t C_DARK = 0x0000;
constexpr int16_t kDockY = 278;
constexpr uint32_t kLiveMs = 30000;
const char* const kTabLabels[] = {"HUNT", "TARGETS", "GPS", "GUARD", "CAPTURE", "SETUP"};

uint16_t networkColor(const ContactObservation& c) {
  if (c.protocol != ContactProtocol::Wifi || c.isClient) return c.isClient ? C_GOLD : C_PINK;
  if (c.fullHandshakeObserved && c.pmkidObserved) return C_VIOLET;
  if (c.fullHandshakeObserved) return C_GREEN;
  if (c.pmkidObserved && c.handshakeMask) return C_VIOLET;
  if (c.pmkidObserved) return C_PINK;
  if (c.handshakeMask) return C_BLUE;
  if (c.ouiWatched) return C_AMBER;
  if (c.starred) return C_GOLD;
  return C_CYAN;
}
const char* networkEvidence(const ContactObservation& c) {
  if (c.fullHandshakeObserved && c.pmkidObserved) return "PMKID + FULL";
  if (c.fullHandshakeObserved) return "FULL HANDSHAKE";
  if (c.pmkidObserved && c.handshakeMask) return "PMKID + PARTIAL";
  if (c.pmkidObserved) return "PMKID";
  if (c.handshakeMask) return "PARTIAL HANDSHAKE";
  if (c.ouiWatched) return "OUI WATCH";
  if (c.starred) return "FAVORITE";
  return "OBSERVED";
}
}  // namespace

bool WardriverUI::begin(SPIClass& spi, const BoardPins& pins) {
  spi_ = &spi;
  pins_ = pins;

  // Deselect every active-low device before sharing the bus with the display.
  pinMode(pins_.tftCs, OUTPUT);
  digitalWrite(pins_.tftCs, HIGH);
  pinMode(pins_.touchCs, OUTPUT);
  digitalWrite(pins_.touchCs, HIGH);
  pinMode(pins_.sdCs, OUTPUT);
  digitalWrite(pins_.sdCs, HIGH);
  if (pins_.nrfCsn >= 0) { pinMode(pins_.nrfCsn, OUTPUT); digitalWrite(pins_.nrfCsn, HIGH); }
  if (pins_.ccCs >= 0) { pinMode(pins_.ccCs, OUTPUT); digitalWrite(pins_.ccCs, HIGH); }
  if (pins_.nrfCe >= 0) { pinMode(pins_.nrfCe, OUTPUT); digitalWrite(pins_.nrfCe, LOW); }
  pinMode(pins_.tftDc, OUTPUT);
  digitalWrite(pins_.tftDc, HIGH);
  if (pins_.tftBacklight >= 0) { pinMode(pins_.tftBacklight, OUTPUT); digitalWrite(pins_.tftBacklight, LOW); }

  // The shared bus is initialized once here; touch, SD, and radios can reuse it.
  spi_->begin(pins_.spiSck, pins_.spiMiso, pins_.spiMosi, -1);
#if defined(FIGLICIOUS_CYD28_2USB) || defined(FIGLICIOUS_NM_C5_CYD)
  // This board profile uses a write-only ST7789 interface.
  displayDetected_ = true;
#elif defined(FIGLICIOUS_FORCE_DISPLAY)
  displayDetected_ = true;  // For display modules without a connected SDO line.
#else
  // ST7796S RDID4: dummy byte, 00, 77, 96. All other devices stay deselected.
  for (unsigned attempt = 0; attempt < 3 && !displayDetected_; ++attempt) {
    spi_->beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(pins_.tftCs, LOW);
    digitalWrite(pins_.tftDc, LOW);
    spi_->transfer(0xD3);
    digitalWrite(pins_.tftDc, HIGH);
    spi_->transfer(0);  // dummy
    spi_->transfer(0);  // manufacturer
    const uint8_t high = spi_->transfer(0);
    const uint8_t low = spi_->transfer(0);
    digitalWrite(pins_.tftCs, HIGH);
    spi_->endTransaction();
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
    displayDetected_ = high == 0x93 && (low == 0x41 || low == 0x42);
#else
    displayDetected_ = high == 0x77 && low == 0x96;
#endif
    delay(10);
  }
#endif
  if (!displayDetected_) { spi_ = nullptr; return false; }
  initDisplay();
  if (pins_.tftBacklight >= 0) digitalWrite(pins_.tftBacklight, HIGH);
  dirty_ = true;
  return true;
}

void WardriverUI::command(uint8_t value) {
  if (!spi_) return;
  spi_->beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins_.tftCs, LOW);
  digitalWrite(pins_.tftDc, LOW);
  spi_->transfer(value);
  digitalWrite(pins_.tftCs, HIGH);
  spi_->endTransaction();
}

void WardriverUI::data(uint8_t value) {
  if (!spi_) return;
  spi_->beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins_.tftCs, LOW);
  digitalWrite(pins_.tftDc, HIGH);
  spi_->transfer(value);
  digitalWrite(pins_.tftCs, HIGH);
  spi_->endTransaction();
}

void WardriverUI::commandData(uint8_t cmd, const uint8_t* bytes, size_t count) {
  if (!spi_) return;
  spi_->beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins_.tftCs, LOW);
  digitalWrite(pins_.tftDc, LOW);
  spi_->transfer(cmd);
  if (count) {
    digitalWrite(pins_.tftDc, HIGH);
    for (size_t i = 0; i < count; ++i) spi_->transfer(bytes[i]);
  }
  digitalWrite(pins_.tftCs, HIGH);
  spi_->endTransaction();
}

void WardriverUI::initDisplay() {
#if defined(FIGLICIOUS_CYD28_2USB) || defined(FIGLICIOUS_NM_C5_CYD)
  command(0x01);
  delay(150);
  command(0x11);
  delay(120);
  const uint8_t madctl = 0x68;
  commandData(0x36, &madctl, 1);
  const uint8_t pixelFormat = 0x55;
  commandData(0x3A, &pixelFormat, 1);
  command(0x20);
  command(0x13);
  command(0x29);
  delay(120);
  fillScreen(C_BG);
#elif defined(FIGLICIOUS_CYD28)
  command(0x01); // ILI9341 software reset.
  delay(150);
  command(0x11); // Sleep out.
  delay(120);
  const uint8_t madctl = 0x28; // Landscape, BGR.
  commandData(0x36, &madctl, 1);
  const uint8_t pixelFormat = 0x55;
  commandData(0x3A, &pixelFormat, 1);
  command(0x29);
  delay(20);
  fillScreen(C_BG);
#else
  delay(10);
  command(0x01);  // Software reset; hardware RESET is tied high.
  delay(120);
  command(0x11);  // Sleep out.
  delay(120);
  const uint8_t madctl = 0x28;  // Landscape (MV) with BGR order.
  commandData(0x36, &madctl, 1);
  const uint8_t pixelFormat = 0x55;  // RGB565.
  commandData(0x3A, &pixelFormat, 1);
  // ST7796S extension, drive timing and gamma registers. Register values
  // cross-checked against Bodmer/TFT_eSPI TFT_Drivers/ST7796_Init.h.
  const uint8_t unlock1 = 0xC3, unlock2 = 0x96;
  commandData(0xF0, &unlock1, 1); commandData(0xF0, &unlock2, 1);
  const uint8_t inversion = 0x01;
  commandData(0xB4, &inversion, 1);
  const uint8_t function[] = {0x80, 0x02, 0x3B};
  commandData(0xB6, function, sizeof(function));
  const uint8_t timing[] = {0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33};
  commandData(0xE8, timing, sizeof(timing));
  const uint8_t power2 = 0x06, power3 = 0xA7, vcom = 0x18;
  commandData(0xC1, &power2, 1); commandData(0xC2, &power3, 1); commandData(0xC5, &vcom, 1);
  delay(120);
  const uint8_t positive[] = {0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54, 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B};
  const uint8_t negative[] = {0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43, 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B};
  commandData(0xE0, positive, sizeof(positive)); commandData(0xE1, negative, sizeof(negative));
  const uint8_t lock1 = 0x3C, lock2 = 0x69;
  commandData(0xF0, &lock1, 1); commandData(0xF0, &lock2, 1);
  command(0x21); // Display inversion on for this module family.
  delay(120);
  command(0x29);  // Display on.
  delay(20);
  fillScreen(C_BG);
#endif
}

void WardriverUI::addressWindow(int16_t x, int16_t y, int16_t w, int16_t h) {
  if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > kPhysicalWidth || y + h > kPhysicalHeight) return;
  const uint16_t x1 = static_cast<uint16_t>(x + w - 1);
  const uint16_t y1 = static_cast<uint16_t>(y + h - 1);
  const uint8_t col[] = {static_cast<uint8_t>(x >> 8), static_cast<uint8_t>(x),
                         static_cast<uint8_t>(x1 >> 8), static_cast<uint8_t>(x1)};
  const uint8_t row[] = {static_cast<uint8_t>(y >> 8), static_cast<uint8_t>(y),
                         static_cast<uint8_t>(y1 >> 8), static_cast<uint8_t>(y1)};
  commandData(0x2A, col, sizeof(col));
  commandData(0x2B, row, sizeof(row));
  command(0x2C);
}

void WardriverUI::pushPixels(const uint16_t* pixels, size_t count) {
  if (!spi_ || !pixels || count == 0) return;
  spi_->beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins_.tftCs, LOW);
  digitalWrite(pins_.tftDc, HIGH);
  spi_->writePixels(pixels, count * sizeof(uint16_t));
  digitalWrite(pins_.tftCs, HIGH);
  spi_->endTransaction();
}

void WardriverUI::fillScreen(uint16_t color) { fillRect(0, 0, kWidth, kHeight, color); }

void WardriverUI::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > kWidth) w = kWidth - x;
  if (y + h > kHeight) h = kHeight - y;
  if (w <= 0 || h <= 0 || !spi_) return;
  if (stripY_ >= 0) {
    const int16_t top = std::max(y, stripY_);
    const int16_t bottom = std::min<int16_t>(y + h, stripY_ + kStripHeight);
    for (int16_t row = top; row < bottom; ++row)
      std::fill_n(strip_ + (row - stripY_) * kWidth + x, w, color);
    return;
  }
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
  const int16_t px = x * kPhysicalWidth / kWidth;
  const int16_t py = y * kPhysicalHeight / kHeight;
  const int16_t pw = ((x + w) * kPhysicalWidth + kWidth - 1) / kWidth - px;
  const int16_t ph = ((y + h) * kPhysicalHeight + kHeight - 1) / kHeight - py;
  addressWindow(px, py, pw, ph);
  const size_t n = static_cast<size_t>(pw) * ph;
#else
  addressWindow(x, y, w, h);
  const size_t n = static_cast<size_t>(w) * h;
#endif
  spi_->beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins_.tftCs, LOW);
  digitalWrite(pins_.tftDc, HIGH);
  for (size_t i = 0; i < n; ++i) spi_->transfer16(color);
  digitalWrite(pins_.tftCs, HIGH);
  spi_->endTransaction();
}

void WardriverUI::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
  fillRect(x, y, w, 1, color);
  fillRect(x, y + h - 1, w, 1, color);
  fillRect(x, y, 1, h, color);
  fillRect(x + w - 1, y, 1, h, color);
}

void WardriverUI::drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color) {
  if (stripY_ >= 0 && (std::max(y0, y1) < stripY_ || std::min(y0, y1) >= stripY_ + kStripHeight)) return;
  const int16_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  const int16_t dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int16_t err = dx + dy;
  while (true) {
    fillRect(x0, y0, 1, 1, color);
    if (x0 == x1 && y0 == y1) break;
    const int16_t e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void WardriverUI::drawCircle(int16_t cx, int16_t cy, int16_t r, uint16_t color) {
  if (stripY_ >= 0 && (cy + r < stripY_ || cy - r >= stripY_ + kStripHeight)) return;
  int16_t x = r, y = 0, err = 0;
  while (x >= y) {
    fillRect(cx + x, cy + y, 1, 1, color); fillRect(cx + y, cy + x, 1, 1, color);
    fillRect(cx - y, cy + x, 1, 1, color); fillRect(cx - x, cy + y, 1, 1, color);
    fillRect(cx - x, cy - y, 1, 1, color); fillRect(cx - y, cy - x, 1, 1, color);
    fillRect(cx + y, cy - x, 1, 1, color); fillRect(cx + x, cy - y, 1, 1, color);
    if (err <= 0) { ++y; err += 2 * y + 1; }
    if (err > 0) { --x; err -= 2 * x + 1; }
  }
}

void WardriverUI::fillCircle(int16_t cx, int16_t cy, int16_t r, uint16_t color) {
  for (int16_t y = -r; y <= r; ++y) {
    const int16_t dx = static_cast<int16_t>(sqrtf(static_cast<float>(r * r - y * y)));
    fillRect(cx - dx, cy + y, dx * 2 + 1, 1, color);
  }
}

const char* WardriverUI::glyph(char c) {
  static const char blank[5] = {0, 0, 0, 0, 0};
  // Five vertical columns, least-significant bit at the top.
  static const char letters[26][5] = {
      {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36},
      {0x3E,0x41,0x41,0x41,0x22}, {0x7F,0x41,0x41,0x22,0x1C},
      {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
      {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F},
      {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01},
      {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
      {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F},
      {0x3E,0x41,0x41,0x41,0x3E}, {0x7F,0x09,0x09,0x09,0x06},
      {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
      {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01},
      {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F},
      {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
      {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}};
  static const char digits[10][5] = {
      {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
      {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
      {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
      {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
      {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}};
  static const char dash[5] = {0x08,0x08,0x08,0x08,0x08};
  static const char period[5] = {0x00,0x60,0x60,0x00,0x00};
  static const char colon[5] = {0x00,0x36,0x36,0x00,0x00};
  static const char slash[5] = {0x20,0x10,0x08,0x04,0x02};
  static const char plus[5] = {0x08,0x08,0x3E,0x08,0x08};
  static const char question[5] = {0x02,0x01,0x51,0x09,0x06};
  static const char percent[5] = {0x63,0x13,0x08,0x64,0x63};
  static const char underscore[5] = {0x40,0x40,0x40,0x40,0x40};
  static const char star[5] = {0x14,0x08,0x3E,0x08,0x14};
  static const char left[5] = {0x08,0x1C,0x2A,0x08,0x08};
  static const char right[5] = {0x08,0x08,0x2A,0x1C,0x08};
  static const char at[5] = {0x3E,0x41,0x5D,0x55,0x1E};
  static const char bracketLeft[5] = {0x00,0x7F,0x41,0x41,0x00};
  static const char bracketRight[5] = {0x00,0x41,0x41,0x7F,0x00};
  if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
  if (c >= '0' && c <= '9') return digits[c - '0'];
  switch (c) {
    case '-': return dash; case '.': return period; case ':': return colon;
    case '/': return slash; case '+': return plus; case '?': return question;
    case '%': return percent; case '_': return underscore; case '*': return star;
    case '<': return left; case '>': return right; case '@': return at;
    case '[': return bracketLeft; case ']': return bracketRight;
    default: return blank;
  }
}

void WardriverUI::text(int16_t x, int16_t y, const char* value, uint16_t fg,
                       uint16_t bg, uint8_t scale, int16_t maxWidth) {
  if (!value || !scale || x < 0 || y < 0 || x >= kWidth) return;
  maxWidth = std::min<int16_t>(maxWidth, kWidth - x);
  if (maxWidth <= 0) return;
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
  if (scale == 1) {
    const int16_t px = x * kPhysicalWidth / kWidth;
    const int16_t py = y * kPhysicalHeight / kHeight;
    const int16_t available = (x + maxWidth) * kPhysicalWidth / kWidth - px;
    const size_t length = strlen(value);
    const size_t chars = std::min<size_t>(length, available / 6);
    const int16_t width = chars * 6;
    if (!width) return;
    uint16_t row[kPhysicalWidth];
    for (int16_t ry = 0; ry < 7 && py + ry < kPhysicalHeight; ++ry) {
      const int16_t sourceY = (py + ry) * kHeight / kPhysicalHeight;
      if (stripY_ >= 0 && (sourceY < stripY_ || sourceY >= stripY_ + kStripHeight)) continue;
      std::fill_n(row, width, bg);
      for (size_t ci = 0; ci < chars; ++ci) {
        const char ch = length > chars && chars >= 4 && ci >= chars - 3 ? '.' : value[ci];
        const char* g = glyph(ch);
        for (int16_t col = 0; col < 5; ++col)
          if ((static_cast<uint8_t>(g[col]) >> ry) & 1U) row[ci * 6 + col] = fg;
      }
      if (stripY_ >= 0) {
        for (int16_t col = 0; col < width; ++col)
          strip_[(sourceY - stripY_) * kWidth + (px + col) * kWidth / kPhysicalWidth] = row[col];
      } else {
        addressWindow(px, py + ry, width, 1);
        pushPixels(row, width);
      }
    }
    return;
  }
#endif
  const size_t chars = std::min<size_t>(strlen(value), maxWidth / (6 * scale));
  const int16_t width = chars * 6 * scale;
  if (!width) return;
  uint16_t row[480];
  for (int16_t ry = 0; ry < 7 * scale && y + ry < kHeight; ++ry) {
    if (stripY_ >= 0 && (y + ry < stripY_ || y + ry >= stripY_ + kStripHeight)) continue;
    std::fill_n(row, width, bg);
    for (size_t ci = 0; ci < chars; ++ci) {
      const char* g = glyph(value[ci]);
      for (int16_t col = 0; col < 5; ++col)
        if ((static_cast<uint8_t>(g[col]) >> (ry / scale)) & 1U)
          std::fill_n(row + ci * 6 * scale + col * scale, scale, fg);
    }
    if (stripY_ >= 0) std::copy_n(row, width, strip_ + (y + ry - stripY_) * kWidth + x);
    else {
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
      const int16_t py = (y + ry) * kPhysicalHeight / kHeight;
      if (py == (y + ry + 1) * kPhysicalHeight / kHeight) continue;
      const int16_t px = x * kPhysicalWidth / kWidth;
      const int16_t pw = (x + width) * kPhysicalWidth / kWidth - px;
      uint16_t scaledRow[320];
      for (int16_t i = 0; i < pw; ++i) {
        const int16_t source = std::max<int16_t>(0, std::min<int16_t>(width - 1, (px + i) * kWidth / kPhysicalWidth - x));
        scaledRow[i] = row[source];
      }
      addressWindow(px, py, pw, 1); pushPixels(scaledRow, pw);
#else
      addressWindow(x, y + ry, width, 1); pushPixels(row, width);
#endif
    }
  }
}

void WardriverUI::textCenter(int16_t x, int16_t y, int16_t width, const char* value,
                             uint16_t fg, uint16_t bg, uint8_t scale) {
  int16_t textWidth = static_cast<int16_t>(strlen(value) * 6 * scale);
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
  if (scale == 1) textWidth = static_cast<int16_t>(strlen(value) * 9);
#endif
  const int16_t offset = std::max<int16_t>(0, (width - textWidth) / 2);
  text(x + offset, y, value, fg, bg, scale, width - offset);
}

const char* WardriverUI::securityName(WifiSecurity security) {
  switch (security) {
    case WifiSecurity::Open: return "OPEN";
    case WifiSecurity::Wep: return "WEP";
    case WifiSecurity::Wpa: return "WPA";
    case WifiSecurity::Wpa2: return "WPA2";
    case WifiSecurity::Wpa3: return "WPA3";
    case WifiSecurity::Enterprise: return "ENTERPRISE";
    default: return "UNKNOWN";
  }
}

const char* WardriverUI::bytesText(uint64_t bytes, char* out, size_t outSize) {
  if (bytes >= 1024ULL * 1024ULL) snprintf(out, outSize, "%llu MB", bytes / (1024ULL * 1024ULL));
  else if (bytes >= 1024ULL) snprintf(out, outSize, "%llu KB", bytes / 1024ULL);
  else snprintf(out, outSize, "%llu B", bytes);
  return out;
}

void WardriverUI::button(int16_t x, int16_t y, int16_t w, int16_t h,
                         const char* label, uint16_t accent, bool active) {
  const uint16_t bg = active ? C_LINE : C_PANEL;
  fillRect(x, y, w, h, bg);
  drawRect(x, y, w, h, active ? accent : C_LINE);
  fillRect(x, y + 5, 2, h - 10, accent);
  fillRect(x + w - 12, y, 10, 1, accent);
  fillRect(x + 2, y + h - 1, 10, 1, accent);
  textCenter(x + 2, y + (h - 7) / 2, w - 4, label, accent, bg);
}

void WardriverUI::drawCyberPig(int16_t centerX, int16_t centerY, uint8_t scale) {
  const int16_t x = centerX - 14 * scale, y = centerY - 13 * scale;
  const auto block = [&](int16_t px, int16_t py, int16_t w, int16_t h, uint16_t color) {
    fillRect(x + px * scale, y + py * scale, w * scale, h * scale, color);
  };
  // A code-native pixel mascot: pig ears, neon visor, snout and cybernetic plate.
  block(3, 2, 7, 8, C_PINK); block(18, 2, 7, 8, C_PINK);
  block(5, 4, 3, 4, C_PIG); block(20, 4, 3, 4, C_PIG);
  block(4, 7, 20, 17, C_PINK); block(2, 9, 24, 12, C_PINK);
  block(4, 9, 20, 12, C_PIG); block(6, 8, 16, 15, C_PIG);
  block(1, 11, 4, 10, C_PANEL_DARK); block(2, 12, 2, 7, C_CYAN);
  block(2, 12, 2, 2, C_GOLD); block(24, 10, 3, 8, C_PANEL_DARK);
  block(3, 9, 22, 6, C_BG); block(5, 10, 18, 3, C_CYAN);
  block(6, 10, 6, 1, C_TEXT); block(16, 11, 5, 1, C_TEXT);
  block(18, 9, 2, 6, C_PINK);
  block(7, 15, 15, 7, C_BG); block(8, 15, 13, 6, C_SNOUT);
  block(9, 15, 10, 1, C_TEXT); block(10, 17, 2, 2, C_BG);
  block(17, 17, 2, 2, C_BG); block(11, 22, 7, 1, C_PINK);
  block(8, 24, 13, 2, C_PANEL_DARK); block(10, 24, 9, 1, C_CYAN);
  block(25, 3, 1, 6, C_CYAN); block(24, 1, 3, 2, C_GOLD);
}

void WardriverUI::drawCyberFigNewton(int16_t centerX, int16_t centerY, uint8_t scale) {
  const int16_t width = 30 * scale, height = 20 * scale;
  const int16_t x = centerX - width / 2, y = centerY - height / 2;
  for (int16_t row = 0; row < height; ++row) {
    if (stripY_ >= 0 && (y + row < stripY_ || y + row >= stripY_ + kStripHeight)) continue;
    const int16_t sourceRow = row * kFigNewtonHeight / height;
    for (int16_t col = 0; col < width; ++col) {
      const uint16_t color = kFigNewtonPixels[sourceRow * kFigNewtonWidth + col * kFigNewtonWidth / width];
      if (color) fillRect(x + col, y + row, 1, 1, color);
    }
  }
}

void WardriverUI::drawCyberBackdrop() {
  fillScreen(C_BG);
  for (int16_t y = 80; y < 278; y += 8) fillRect(0, y, 480, 1, C_PANEL_DARK);
  drawLine(0, 77, 116, 77, C_PINK); drawLine(116, 77, 122, 83, C_PINK);
  drawLine(360, 275, 480, 275, C_CYAN); drawLine(354, 269, 360, 275, C_CYAN);
}

void WardriverUI::drawLoading(const AppState& state, uint8_t completed) {
  if (!displayDetected_ || !spi_) return;
  completed = std::min<uint8_t>(completed, 4);
  for (stripY_ = 0; stripY_ < kHeight; stripY_ += kStripHeight) {
    drawLoadingFrame(state, completed);
    flushStrip();
    yield();
  }
  stripY_ = -1;
  dirty_ = true;
}

void WardriverUI::drawLoadingFrame(const AppState& state, uint8_t completed) {
  fillScreen(C_BG);
  for (int16_t y = 8; y < 320; y += 16) fillRect(0, y, 480, 1, C_PANEL_DARK);
  drawCircle(240, 76, 52, C_LINE);
  drawLine(128, 76, 176, 76, C_CYAN); drawLine(304, 76, 352, 76, C_PINK);
  fillRect(128, 73, 3, 7, C_CYAN); fillRect(350, 73, 3, 7, C_PINK);
  drawCyberFigNewton(240, 76, 3);
  textCenter(2, 132, 480, "FIGLICIOUS", C_PINK, C_BG, 4);
  textCenter(0, 130, 480, "FIGLICIOUS", C_TEXT, C_BG, 4);
  textCenter(0, 172, 480, "FIGLICIOUS " PIG_VERSION " / AUDIT", C_CYAN, C_BG);
  const char* names[] = {"DISPLAY", "MICRO SD", "GPS UART", "WIFI + BLE"};
  const char* status[] = {"READY", state.sdAvailable ? "READY" : "NO CARD",
                          state.gps.receiverDetected ? "ONLINE" : "LISTENING",
                          state.wifiReady ? (state.bleAvailable ? "READY" : "WIFI OK") : "CHECK"};
  for (uint8_t i = 0; i < 4; ++i) {
    const int16_t x = 20 + i * 116;
    const bool done = i < completed;
    fillCircle(x + 4, 214, 3, done ? C_CYAN : C_LINE);
    text(x + 14, 211, names[i], C_MUTED, C_BG, 1, 98);
    text(x + 14, 230, done ? status[i] : "WAIT", done ? C_TEXT : C_MUTED, C_BG, 1, 98);
  }
  fillRect(32, 263, 416, 4, C_LINE);
  fillRect(32, 263, completed * 104, 4, C_CYAN);
  textCenter(0, 286, 480, completed == 4 ? "FIG ONLINE / READY TO SCAN" : "BOOTING FIGLICIOUS", C_MUTED, C_BG);
}

void WardriverUI::drawChrome(const AppState& state) {
  fillRect(0, 0, 480, 40, C_PANEL_DARK);
  drawCyberFigNewton(22, 20, 1);
  text(48, 7, "FIGLICIOUS", C_TEXT, C_PANEL_DARK, 2, 150);
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
  text(49, 28, "2.8 NEWTONS", C_PINK, C_PANEL_DARK, 1, 145);
#else
  text(49, 28, "FIG//SIGNAL OPS", C_PINK, C_PANEL_DARK, 1, 145);
#endif
  const char* labels[] = {state.gps.hasFix ? "GPS FIX" : (state.gps.receiverDetected ? "GPS SEEK" : "GPS --"),
                         state.sdAvailable ? (state.logWriteFailed ? "SD ERR" : "SD OK") : "SD --"};
  for (uint8_t i = 0; i < 2; ++i) {
    const int16_t x = 208 + i * 86;
    fillCircle(x, 13, 3, i == 0 ? (state.gps.hasFix ? C_CYAN : C_AMBER) :
               (state.sdAvailable && !state.logWriteFailed ? C_CYAN : C_AMBER));
    text(x + 9, 10, labels[i], C_TEXT, C_PANEL_DARK, 1, 72);
  }
  char power[16];
  if (state.batteryAvailable) snprintf(power, sizeof(power), "%u%%", state.batteryPercent);
  else snprintf(power, sizeof(power), "--%%");
  drawRect(412, 8, 18, 10, C_MUTED); fillRect(430, 11, 2, 4, C_MUTED);
  if (state.batteryAvailable) fillRect(414, 10, 14 * state.batteryPercent / 100, 6, C_CYAN);
  text(438, 10, power, C_MUTED, C_PANEL_DARK, 1, 42);
  const char* phase = state.tattle.active ? "TATTLE TALE" : state.pmkidProbeActive ? "PMKID CHECK" : state.reconnectActive ? (state.reconnectScope == ReconnectScope::Channel ? "CHANNEL WATCH" : "RECONNECT TEST") : state.monitoringActive ? "TARGET MONITOR" : !state.scanningEnabled ? "PAUSED" : state.captureChannel ? "CHANNEL HELD" : state.wifiScanInProgress ? "WIFI SCAN" :
                       state.bleScanInProgress ? "BLE SCAN" : "SCANNING";
  text(208, 28, phase, state.scanningEnabled ? C_CYAN : C_AMBER, C_PANEL_DARK, 1, 140);
  text(355, 28, state.gps.hasFix ? "GPS LOGGING" : "AWAITING FIX", C_MUTED, C_PANEL_DARK, 1, 120);
  for (uint8_t i = 0; i < 6; ++i) {
    const bool active = static_cast<uint8_t>(tab_) == i;
    fillRect(i * 80, 43, 79, 30, C_PANEL);
    textCenter(i * 80, 54, 79, kTabLabels[i], active ? C_CYAN : C_MUTED, C_PANEL);
    fillRect(i * 80 + 8, 71, 63, 2, active ? C_PINK : C_PANEL);
  }
}

void WardriverUI::drawDock(const AppState& state) {
  fillRect(0, kDockY, 480, 42, C_PANEL_DARK);
  button(8, 284, 144, 30, state.reconnectActive ? "STOP TEST" : state.monitoringActive ? "STOP MONITOR" : state.scanningEnabled ? "PAUSE HUNT" : "START HUNT", state.scanningEnabled ? C_AMBER : C_CYAN, true);
  const char* filters[] = {"TYPE: ALL", "TYPE: WIFI", "TYPE: BLE", "TYPE: CLIENTS", "TYPE: REVIEW"};
  const char* sorts[] = {"SORT: SIGNAL", "SORT: RECENT", "SORT: SEEN", "SORT: NAME"};
  button(160, 284, 144, 30, filters[static_cast<uint8_t>(filter_)], C_CYAN);
  button(312, 284, 160, 30, sorts[static_cast<uint8_t>(sort_)], C_MUTED);
}

uint8_t WardriverUI::sortedContacts(const AppState& state, uint8_t* ids) const {
  uint8_t n = 0;
  for (uint8_t i = 0; i < state.contactCount && i < kMaxContacts; ++i) {
    const auto& c = state.contacts[i];
    if (filter_ == Filter::Wifi && c.protocol != ContactProtocol::Wifi) continue;
    if (filter_ == Filter::Ble && c.protocol != ContactProtocol::Ble) continue;
    if (filter_ == Filter::Clients && !c.isClient) continue;
    if (filter_ == Filter::Review && !c.review) continue;
    ids[n++] = i;
  }
  std::sort(ids, ids + n, [&](uint8_t a, uint8_t b) {
    const auto& x = state.contacts[a]; const auto& y = state.contacts[b];
    if (sort_ == Sort::Rssi) return x.rssiDbm > y.rssiDbm;
    if (sort_ == Sort::Recency) return static_cast<int32_t>(x.lastSeenMs - y.lastSeenMs) > 0;
    if (sort_ == Sort::Sightings) return x.sightings > y.sightings;
    return strcasecmp(x.name, y.name) < 0;
  });
  return n;
}

void WardriverUI::radarPoint(const ContactObservation& c, int16_t& x, int16_t& y) {
  // Stable decorative angle from address. RSSI determines radius, never bearing.
  uint32_t hash = 2166136261UL;
  for (const char* p = c.address; *p; ++p) hash = (hash ^ static_cast<uint8_t>(*p)) * 16777619UL;
  const float angle = (hash % 360) * 0.017453293f;
  const int16_t radius = std::max(10, std::min(72, (-c.rssiDbm - 25) * 72 / 75));
  x = 104 + lroundf(cosf(angle) * radius);
  y = 170 + lroundf(sinf(angle) * radius);
}

void WardriverUI::drawRadar(const AppState& state) {
  drawCircle(104, 170, 76, C_LINE); drawCircle(104, 170, 50, C_LINE);
  drawCircle(104, 170, 25, C_LINE);
  drawLine(28, 170, 180, 170, C_PANEL);
  drawLine(104, 94, 104, 246, C_PANEL);
  const float angle = (frameMs_ % 6000) * 0.001047198f;
  if (state.scanningEnabled) {
    drawLine(104, 170, 104 + cosf(angle - 0.15f) * 73, 170 + sinf(angle - 0.15f) * 73, C_LINE);
    drawLine(104, 170, 104 + cosf(angle) * 74, 170 + sinf(angle) * 74, C_CYAN);
  }
  drawCyberFigNewton(104, 170, 1);
  for (uint8_t i = 0; i < state.contactCount; ++i) {
    const auto& point = radarPoints_[i];
    if (stripY_ >= 0 && (point.y + 5 < stripY_ || point.y - 5 >= stripY_ + kStripHeight)) continue;
    drawCircle(point.x, point.y, 5, C_LINE); fillCircle(point.x, point.y, 2, point.color);
  }
  textCenter(14, 252, 180, "SIGNAL / NO BEARING", C_MUTED, C_BG);
}

void WardriverUI::drawHunt(const AppState& state) {
  uint16_t live = 0;
  for (uint8_t i = 0; i < state.contactCount; ++i) if (frameMs_ - state.contacts[i].lastSeenMs <= kLiveMs) ++live;
  char line[48];
  snprintf(line, sizeof(line), "%u IN RANGE", live);
  text(18, 82, line, C_CYAN, C_BG, 1, 185);
  drawRadar(state);
  drawList(state, true);
}

void WardriverUI::drawList(const AppState& state, bool compact) {
  const int16_t x = compact ? 208 : 12;
  const int16_t w = compact ? 260 : 456;
  const uint8_t perPage = compact ? 3 : 4;
  const uint8_t count = sortedCount_;
  const uint8_t pages = std::max<int>(1, (count + perPage - 1) / perPage);
  const uint8_t page = std::min<int>(contactPage_, pages - 1);
  char line[80];
  if (compact) snprintf(line, sizeof(line), "%lu SEEN / %lu SCANS", static_cast<unsigned long>(state.observations), static_cast<unsigned long>(state.scanCount));
  else snprintf(line, sizeof(line), "%u CACHED / %lu OBSERVATIONS", count, static_cast<unsigned long>(state.observations));
  text(x + 4, 82, line, C_MUTED, C_BG, 1, w - 4);
  if (!count) {
    text(x + 14, 133, "WAITING FOR SIGNALS", C_TEXT, C_BG, 1, w - 20);
    text(x + 14, 157, state.scanningEnabled ? "LISTENING TO WIFI + BLE" : "TAP START HUNT TO BEGIN", C_MUTED, C_BG, 1, w - 20);
    if (state.wifiScanFailed || state.bleScanFailed) text(x + 14, 181, "RADIO SCAN ERROR / RETRYING", C_AMBER, C_BG, 1, w - 20);
  }
  for (uint8_t row = 0; row < perPage && page * perPage + row < count; ++row) {
    const auto& c = state.contacts[sortedIds_[page * perPage + row]];
    const int16_t y = 100 + row * (compact ? 46 : 35);
    const int16_t h = compact ? 42 : 31;
    const uint16_t color = networkColor(c);
    fillRect(x, y, w, h, C_PANEL);
    fillRect(x, y + 6, 2, h - 12, color);
    const bool revealed = c.hiddenSsid && c.ssidResolved && strcasecmp(c.name, c.address);
    const char* name = c.hiddenSsid && !revealed ? c.address : c.name[0] ? c.name : "UNNAMED";
    if (c.starred) text(x + 9, y + 6, "*", C_GOLD, C_PANEL);
    const int16_t nameWidth = w - (c.starred ? 94 : 86);
    uint8_t nameScale = 1;
    char shortenedName[34];
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
    if (compact && c.protocol == ContactProtocol::Wifi && !c.isClient && !(c.hiddenSsid && !revealed)) {
      nameScale = 2;
      const size_t maxChars = nameWidth / (6 * nameScale);
      if (strlen(name) > maxChars && maxChars >= 4) {
        memcpy(shortenedName, name, maxChars - 3);
        memcpy(shortenedName + maxChars - 3, "...", 4);
        name = shortenedName;
      }
    }
#else
    (void)shortenedName;
#endif
    const int16_t nameY = y + (nameScale == 2 ? 4 : 6);
    text(x + (c.starred ? 18 : 10), nameY, name, revealed ? C_VIOLET : C_TEXT, C_PANEL, nameScale, nameWidth);
    if (revealed && nameScale == 1) text(x + (c.starred ? 19 : 11), nameY, name, C_VIOLET, C_PANEL, nameScale, nameWidth - 1);
    snprintf(line, sizeof(line), "%d", c.rssiDbm);
    text(x + w - 40, y + 6, line, color, C_PANEL, 1, 34);
    const bool stale = frameMs_ - c.lastSeenMs > kLiveMs;
    if (c.isClient) snprintf(line, sizeof(line), "WIFI CLIENT / %s", c.review ? "REVIEW REPEATS" : c.trusted ? "TRUSTED" : "OBSERVED");
    else if (c.protocol == ContactProtocol::Wifi)
      snprintf(line, sizeof(line), "CH%u %s / %s", c.channel, networkEvidence(c), stale ? "STALE" : "LIVE");
    else snprintf(line, sizeof(line), "BLE / SEEN %u / %s", c.sightings, stale ? "STALE" : "LIVE");
    const bool hasTimer = c.protocol == ContactProtocol::Wifi && !c.isClient && c.apTimerSeen;
    if (!compact && hasTimer) {
      const size_t used = strlen(line);
      snprintf(line + used, sizeof(line) - used, " / TSF %lluH %02lluM %02lluS",
               (unsigned long long)(c.advertisedTsfUs / 3600000000ULL),
               (unsigned long long)((c.advertisedTsfUs / 60000000ULL) % 60),
               (unsigned long long)((c.advertisedTsfUs / 1000000ULL) % 60));
    }
    text(x + 10, y + (nameScale == 2 ? 22 : 21), line, c.protocol == ContactProtocol::Wifi && !c.isClient ? color : C_MUTED, C_PANEL, 1, w - 18);
    if (compact && hasTimer) {
      snprintf(line, sizeof(line), "TSF AGE %lluH %02lluM %02lluS", (unsigned long long)(c.advertisedTsfUs / 3600000000ULL), (unsigned long long)((c.advertisedTsfUs / 60000000ULL) % 60), (unsigned long long)((c.advertisedTsfUs / 1000000ULL) % 60));
      text(x + 10, y + (nameScale == 2 ? 34 : 33), line, C_MUTED, C_PANEL, 1, w - 18);
    }
  }
  char label[24]; snprintf(label, sizeof(label), "%u / %u", page + 1, pages);
  button(x, 242, 42, 30, "<", C_CYAN);
  textCenter(x + 44, 253, w - 88, label, C_MUTED, C_BG);
  button(x + w - 42, 242, 42, 30, ">", C_CYAN);
}

void WardriverUI::drawGps(const AppState& state) {
  const auto& gps = state.gps;
  text(18, 87, "SATELLITE UPLINK / ATGM336H", C_CYAN, C_BG);
  text(18, 111, gps.hasFix ? "POSITION LOCKED" : (gps.receiverDetected ? "ACQUIRING SATELLITES" : "WAITING FOR RECEIVER"),
       gps.hasFix ? C_TEXT : C_AMBER, C_BG, 2, 440);
  char line[70];
  if (gps.hasFix) {
    snprintf(line, sizeof(line), "LAT  %+.6f", gps.latitude); text(18, 143, line, C_TEXT, C_BG, 2, 440);
    snprintf(line, sizeof(line), "LON  %+.6f", gps.longitude); text(18, 168, line, C_TEXT, C_BG, 2, 440);
  } else {
    text(18, 148, "TAKE THE GPS OUTSIDE WITH A CLEAR SKY VIEW", C_MUTED, C_BG);
    text(18, 169, "UNLOCATED OBSERVATIONS STAY IN THE LOCAL LOG", C_MUTED, C_BG);
  }
  snprintf(line, sizeof(line), "SAT %u   HDOP %.1f   SPEED %s", gps.satellites, gps.hdop, gps.hasFix ? "LIVE" : "--");
  text(18, 203, line, C_CYAN, C_BG);
  if (gps.hasFix) snprintf(line, sizeof(line), "%.1f KM/H   COURSE %.0f   ALT %.1f M", gps.speedKmh, gps.courseDegrees, gps.altitudeMeters);
  else snprintf(line, sizeof(line), "UART 9600 BAUD / GPS TX TO D7");
  text(18, 224, line, C_MUTED, C_BG);
  snprintf(line, sizeof(line), "UTC %s %s", gps.utcDate[0] ? gps.utcDate : "---- -- --", gps.utcTime[0] ? gps.utcTime : "--:--:--");
  text(18, 250, line, C_TEXT, C_BG);
  snprintf(line, sizeof(line), "OBSERVER / %s", state.observerMac);
  text(18, 268, line, C_MUTED, C_BG);
}

void WardriverUI::drawStats(const AppState& state) {
  const char* labels[] = {"KNOWN DEVICES", "REPEAT DEVICES", "REVIEW CUES", "OBSERVATIONS"};
  const uint32_t values[] = {state.knownDevices, state.repeatDevices, state.reviewDevices, state.observations};
  char line[64];
  for (uint8_t i = 0; i < 4; ++i) {
    const int16_t x = 12 + (i % 2) * 234, y = 84 + (i / 2) * 61;
    fillRect(x, y, 222, 55, C_PANEL);
    text(x + 12, y + 9, labels[i], C_MUTED, C_PANEL);
    snprintf(line, sizeof(line), "%lu", static_cast<unsigned long>(values[i]));
    text(x + 12, y + 28, line, i == 2 ? C_PINK : C_CYAN, C_PANEL, 2, 198);
  }
  snprintf(line, sizeof(line), "TRIP %.2f KM   GPS LOG ROWS %lu", state.distanceMeters / 1000.0f, static_cast<unsigned long>(state.loggedRows));
  text(18, 217, line, C_TEXT, C_BG);
  snprintf(line, sizeof(line), "REPEATS ARE REVIEW CUES / NOT PROOF OF TRACKING");
  text(18, 238, line, C_MUTED, C_BG);
  snprintf(line, sizeof(line), "RAW %lu DROP %lu EAPOL %lu PMKID %lu", (unsigned long)state.capturedFrames, (unsigned long)state.captureDropped, (unsigned long)state.captureEapol, (unsigned long)state.capturePmkids);
  text(18, 260, state.captureWriteFailed ? "RAW CAPTURE ERROR / RETRY SD" : line, state.captureWriteFailed ? C_AMBER : C_MUTED, C_BG);
}

void WardriverUI::drawPigotchi(const AppState& state) {
  fillRect(12, 84, 210, 188, C_PANEL);
  textCenter(12, 94, 210, "PIGOTCHI", C_TEXT, C_PANEL, 2);
  drawCyberPig(116, 166, 4);
  textCenter(12, 228, 210, state.pigMood, state.reviewDevices ? C_AMBER : C_CYAN, C_PANEL);
  char line[64]; snprintf(line, sizeof(line), "LEVEL %u / %s", state.pigLevel, state.pigLevel >= 3 ? "GUARDIAN" : state.pigLevel == 2 ? "SCOUT" : "PIGLET");
  textCenter(12, 250, 210, line, C_PINK, C_PANEL);
  text(238, 87, "SNOUT STATUS / LOCAL GUARD", C_CYAN, C_BG);
  const char* message = state.pigMessage;
  int16_t y = 114;
  while (*message && y < 175) {
    unsigned length = std::min<size_t>(34, strlen(message));
    if (message[length] && length == 34) while (length > 1 && message[length] != ' ') --length;
    memcpy(line, message, length); line[length] = 0;
    text(238, y, line, C_TEXT, C_BG, 1, 228); y += 17; message += length; while (*message == ' ') ++message;
  }
  snprintf(line, sizeof(line), "KNOWN DEVICES %lu", (unsigned long)state.knownDevices); text(238, 187, line, C_MUTED, C_BG);
  snprintf(line, sizeof(line), "REPEATS %lu", (unsigned long)state.repeatDevices); text(238, 209, line, C_MUTED, C_BG);
  snprintf(line, sizeof(line), "REVIEW CUES %lu", (unsigned long)state.reviewDevices); text(238, 231, line, state.reviewDevices ? C_AMBER : C_CYAN, C_BG);
  text(238, 257, "TAP THE PIG TO RETURN", C_PINK, C_BG);
}

void WardriverUI::drawFiles(const AppState& state) {
  text(18, 85, "DATA TROUGH / LOCAL CAPTURES", C_CYAN, C_BG);
  button(354, 80, 114, 28, state.sdAvailable && !state.logWriteFailed ? "REFRESH" : "RETRY SD", C_CYAN);
  if (!state.sdAvailable || state.logWriteFailed) {
    text(18, 135, state.logWriteFailed ? "SD LOG WRITE FAILED" : "NO SD CARD MOUNTED", C_AMBER, C_BG, 2, 440);
    text(18, 169, "INSERT A FAT32 CARD AND TAP RETRY SD", C_MUTED, C_BG);
    return;
  }
  char line[68], used[24], total[24];
  bytesText(state.sdUsedBytes, used, sizeof(used)); bytesText(state.sdTotalBytes, total, sizeof(total));
  snprintf(line, sizeof(line), "%s USED / %s", used, total); text(18, 114, line, C_MUTED, C_BG);
  const uint8_t pages = std::max<int>(1, (state.sdEntryCount + 3) / 4);
  const uint8_t page = std::min<int>(filePage_, pages - 1);
  if (!state.sdEntryCount) text(18, 150, "NO FILES IN ROOT DIRECTORY", C_MUTED, C_BG);
  for (uint8_t row = 0; row < 4 && page * 4 + row < state.sdEntryCount; ++row) {
    const auto& entry = state.sdEntries[page * 4 + row];
    const int16_t y = 132 + row * 25;
    fillRect(12, y, 456, 22, C_PANEL);
    text(20, y + 7, entry.name, C_TEXT, C_PANEL, 1, 330);
    bytesText(entry.size, used, sizeof(used));
    text(370, y + 7, entry.isDirectory ? "DIR" : used, C_MUTED, C_PANEL, 1, 90);
  }
  button(12, 242, 42, 30, "<", C_CYAN); button(426, 242, 42, 30, ">", C_CYAN);
  snprintf(line, sizeof(line), "%u/%u  %s", page + 1, pages, state.logPath);
  textCenter(58, 253, 364, line, C_MUTED, C_BG);
}

void WardriverUI::drawSetup(const AppState& state) {
  text(18, 85, "FIGLICIOUS / FIELD SETTINGS", C_CYAN, C_BG);
  button(12, 105, 456, 36, state.honorNomap ? "HONOR _NOMAP / _OPTOUT: ON" : "HONOR _NOMAP / _OPTOUT: OFF", C_CYAN, state.honorNomap);
  button(12, 149, 456, 36, "EXPORT GPS-TAGGED CACHE / WIGLE CSV", state.sdAvailable ? C_CYAN : C_MUTED);
  button(12, 193, 456, 31, state.webEnabled ? "FIGLICIOUS WEB WIFI: ON / TAP TO DISCONNECT" : "FIGLICIOUS WEB WIFI: OFF / TAP TO CONNECT", C_PINK, state.webEnabled);
  char line[80];
  text(18, 233, state.webProvisioning ? state.webSsid : state.webUrl[0] ? state.webUrl : state.webStatus, C_CYAN, C_BG, 1, 444);
  snprintf(line, sizeof(line), "DASHBOARD LOGIN FIG / PASSWORD SET");
  text(18, 250, line, C_MUTED, C_BG, 1, 444);
  text(18, 267, state.webProvisioning ? "SETUP: JOIN HOTSPOT / OPEN 192.168.4.1" : "TAP THE PIG FOR PIGOTCHI / LOCAL DATA ONLY", C_MUTED, C_BG, 1, 444);
}

void WardriverUI::selectContact(const ContactObservation& contact, bool foxhunt) {
  strncpy(selectedAddress_, contact.address, sizeof(selectedAddress_) - 1);
  selectedProtocol_ = contact.protocol;
  selectedClient_ = contact.isClient;
  detail_ = true; foxhunting_ = foxhunt; dirty_ = true;
  reconnectPanel_ = false; tattlePanel_ = false;
  strcpy(reconnectStation_, "00:00:00:00:00:00");
}

void WardriverUI::cycleReconnectScope(const AppState& state, const ContactObservation& contact) {
  if (!strcmp(reconnectStation_, "00:00:00:00:00:00")) {
    strcpy(reconnectStation_, "FF:FF:FF:FF:FF:FF");
    return;
  }
  int current = -1;
  if (strcmp(reconnectStation_, "FF:FF:FF:FF:FF:FF")) {
    for (uint8_t i = 0; i < state.labStationCount; ++i)
      if (!strcasecmp(state.labStations[i].bssid, contact.address) &&
          !strcasecmp(state.labStations[i].address, reconnectStation_)) current = i;
  }
  for (uint8_t i = current + 1; i < state.labStationCount; ++i)
    if (!strcasecmp(state.labStations[i].bssid, contact.address)) {
      memcpy(reconnectStation_, state.labStations[i].address, sizeof(reconnectStation_));
      reconnectStation_[sizeof(reconnectStation_) - 1] = 0;
      return;
    }
  strcpy(reconnectStation_, "00:00:00:00:00:00");
}

bool WardriverUI::selectedWifiTarget(const AppState& state, ContactObservation& contact, char station[18]) const {
  const auto* selected = selectedContact(state);
  if (!selected || selected->protocol != ContactProtocol::Wifi || selected->isClient || !selected->channel) return false;
  contact = *selected;
  strcpy(station, reconnectStation_);
  return true;
}

bool WardriverUI::selectedDevice(const AppState& state, ContactObservation& contact) const {
  const auto* selected = selectedContact(state); if (!selected) return false; contact = *selected; return true;
}

const ContactObservation* WardriverUI::selectedContact(const AppState& state) const {
  for (uint8_t i = 0; i < state.contactCount; ++i)
    if (state.contacts[i].protocol == selectedProtocol_ && state.contacts[i].isClient == selectedClient_ && strcmp(selectedAddress_, state.contacts[i].address) == 0) return &state.contacts[i];
  return nullptr;
}

void WardriverUI::drawTattle(const AppState& state, const ContactObservation& target) {
  const auto& run = state.tattle;
  const bool matches = !strcasecmp(run.bssid, target.address);
  button(12, 81, 82, 28, "< BACK", C_CYAN);
  textCenter(102, 91, 216, "TATTLE TALE", C_PINK, C_BG);
  button(326, 81, 142, 28, run.active && matches ? "STOP WATCH" : "DETAILS", C_CYAN);
  const bool revealed = (matches && run.evidenceCount) || target.ssidResolved;
  const char* name = matches && run.evidenceCount ? run.ssid : target.hiddenSsid && !revealed ? target.address : target.name;
  text(18, 121, name, target.hiddenSsid && revealed ? C_VIOLET : C_TEXT, C_BG, 2, 444);
  if (target.hiddenSsid && revealed) text(19, 121, name, C_VIOLET, C_BG, 2, 443);
  char line[80];
  snprintf(line, sizeof(line), "%s / CH %u%s", target.address, target.channel, target.hiddenSsid ? " / HIDDEN" : "");
  text(18, 146, line, C_MUTED, C_BG);
  if (target.apTimerSeen) snprintf(line, sizeof(line), "TSF AGE %lluH %02lluM / NOT VERIFIED OS UPTIME", (unsigned long long)(target.advertisedTsfUs / 3600000000ULL), (unsigned long long)((target.advertisedTsfUs / 60000000ULL) % 60));
  else snprintf(line, sizeof(line), "TSF AGE: NOT OBSERVED");
  text(18, 162, line, C_MUTED, C_BG);
  snprintf(line, sizeof(line), "CLIENT: %s", !strcmp(reconnectStation_, "FF:FF:FF:FF:FF:FF") || !strcmp(reconnectStation_, "00:00:00:00:00:00") ? "ALL OBSERVED CLIENTS" : reconnectStation_);
  button(12, 179, 456, 26, line, C_CYAN);
  button(12, 212, 222, 29, "REVEAL / PACKETS 60S", C_PINK);
  button(246, 212, 222, 29, "RECONNECT WATCH 180S", C_CYAN);
  if (matches && run.active) snprintf(line, sizeof(line), "OBSERVING / %luS / %lu TARGET FRAMES", (unsigned long)((run.durationMs - std::min(run.durationMs, uint32_t(frameMs_ - run.startedMs)) + 999) / 1000), (unsigned long)run.frames);
  else if (matches && run.completed) snprintf(line, sizeof(line), "WINDOW COMPLETED / SSID EVIDENCE %u", run.evidenceCount);
  else if (matches && run.failed) snprintf(line, sizeof(line), "CAPTURE OR LOG ERROR / REVIEW STORAGE");
  else snprintf(line, sizeof(line), "PASSIVE WATCH / REBOOT YOUR LAB AP MANUALLY");
  text(18, 249, line, C_CYAN, C_BG);
  text(18, 267, "DETAILS, CLIENT TABLE AND PACKET REFERENCES IN WEB UI", C_MUTED, C_BG);
}

void WardriverUI::drawDetail(const AppState& state) {
  const auto* chosen = selectedContact(state);
  if (chosen && tattlePanel_ && chosen->protocol == ContactProtocol::Wifi && !chosen->isClient) { drawTattle(state, *chosen); return; }
  button(12, 81, 82, 28, "< BACK", C_CYAN);
  button(326, 81, 142, 28, reconnectPanel_ ? "RESUME SCAN" : (chosen && chosen->protocol == ContactProtocol::Wifi && !chosen->isClient ? "TATTLE TALE" : (foxhunting_ ? "DETAILS" : "LOCATE SIGNAL")), C_CYAN, foxhunting_ && !reconnectPanel_);
  const auto* c = selectedContact(state);
  if (!c) { text(18, 140, "CONTACT LEFT THE LIVE CACHE", C_AMBER, C_BG); return; }
  char line[70];
  if (c->protocol == ContactProtocol::Wifi && !c->isClient) button(102, 81, 216, 28, reconnectPanel_ ? "< DEVICE DETAILS" : "TARGET & MONITOR", C_AMBER, reconnectPanel_);
  else button(102, 81, 216, 28, c->trusted ? "REMOVE TRUSTED STATUS" : "TRUST MY / KNOWN DEVICE", C_CYAN, c->trusted);
  if (reconnectPanel_ && c->protocol == ContactProtocol::Wifi && !c->isClient) {
    const bool revealed = c->hiddenSsid && c->ssidResolved && strcasecmp(c->name, c->address);
    const char* shown = c->hiddenSsid && !revealed ? c->address : c->name;
    text(18, 121, shown, revealed ? C_PINK : C_TEXT, C_BG, 2, 444);
    if (revealed) text(19, 121, shown, C_PINK, C_BG, 2, 443);
    snprintf(line, sizeof(line), "AP %s / CHANNEL %u", c->address, c->channel);
    text(18, 148, line, C_MUTED, C_BG);
    if (state.monitorApEstimateAvailable) snprintf(line, sizeof(line), "AP EST %+.6f %+.6f / BEST %d DBM", state.monitorApLatitude, state.monitorApLongitude, state.monitorApEstimateRssi);
    else snprintf(line, sizeof(line), "AP ESTIMATE: AWAITING GPS + AP TRANSMISSIONS");
    text(18, 160, line, C_MUTED, C_BG);
    snprintf(line, sizeof(line), "SCOPE: %s", !strcmp(reconnectStation_, "00:00:00:00:00:00") ? "CHANNEL / PASSIVE WATCH" : !strcmp(reconnectStation_, "FF:FF:FF:FF:FF:FF") ? "THIS AP / ALL CLIENTS" : reconnectStation_);
    button(12, 176, 456, 26, line, C_AMBER);
    button(12, 207, 456, 31, state.reconnectActive ? (state.reconnectScope == ReconnectScope::Channel ? "STOP CHANNEL WATCH" : "STOP RECONNECT TEST") : !strcmp(reconnectStation_, "00:00:00:00:00:00") ? "CHANNEL RECONNECT WATCH + CAPTURE" : !strcmp(reconnectStation_, "FF:FF:FF:FF:FF:FF") ? "AP RECONNECT + CAPTURE" : "CLIENT RECONNECT + CAPTURE", C_CYAN, state.reconnectActive);
    if (state.reconnectActive || state.reconnectAttempts) snprintf(line, sizeof(line), "TX %u / ACCEPTED %u / EAPOL %lu / PMKID %lu", state.reconnectAttempts, state.reconnectAccepted, (unsigned long)state.monitorEapol, (unsigned long)state.monitorPmkids);
    else snprintf(line, sizeof(line), "TARGET FRAMES %lu / EAPOL %lu / PMKID %lu", (unsigned long)state.monitorFrames, (unsigned long)state.monitorEapol, (unsigned long)state.monitorPmkids);
    text(18, 249, line, C_CYAN, C_BG);
    if (state.pmkidProbeStation[0]) snprintf(line, sizeof(line), "TESTER %s / PROBE PMKIDS %lu", state.pmkidProbeStation, (unsigned long)state.pmkidProbeFinds);
    else snprintf(line, sizeof(line), "DEVICE %s / M1 %lu M2 %lu M3 %lu M4 %lu", state.observerMac, (unsigned long)state.monitorKeyFrames[0], (unsigned long)state.monitorKeyFrames[1], (unsigned long)state.monitorKeyFrames[2], (unsigned long)state.monitorKeyFrames[3]);
    text(18, 268, line, C_MUTED, C_BG);
    return;
  }
  text(18, 121, c->name, C_TEXT, C_BG, 2, 444);
  text(18, 147, c->address, C_MUTED, C_BG);
  const bool stale = frameMs_ - c->lastSeenMs > kLiveMs;
  snprintf(line, sizeof(line), "%d DBM / BEST %d / SEEN %u / %s", c->rssiDbm, c->bestRssiDbm, c->sightings, stale ? "STALE" : "LIVE");
  text(18, 170, line, C_CYAN, C_BG);
  if (foxhunting_) {
    fillRect(18, 198, 444, 22, C_PANEL);
    fillRect(18, 198, std::max(0, std::min(444, (c->rssiDbm + 100) * 444 / 70)), 22, stale ? C_MUTED : C_CYAN);
    text(18, 238, "MOVE SLOWLY / STRONGER SIGNAL FILLS THE BAR", C_TEXT, C_BG);
    text(18, 258, "SIGNAL STRENGTH ONLY / NO DISTANCE OR DIRECTION", C_MUTED, C_BG);
  } else {
    if (c->isClient) snprintf(line, sizeof(line), "WIFI CLIENT / AP %s", c->parentBssid);
    else if (c->protocol == ContactProtocol::Wifi) snprintf(line, sizeof(line), "WIFI / CH %u / %s", c->channel, securityName(c->security));
    else snprintf(line, sizeof(line), "BLUETOOTH LE / PASSIVE ADVERTISEMENT");
    text(18, 198, line, C_TEXT, C_BG);
    if (c->isClient) snprintf(line, sizeof(line), "IP %s", c->ipAddress);
    else if (c->hasLocation) snprintf(line, sizeof(line), "GPS %+.6f, %+.6f", c->latitude, c->longitude);
    else snprintf(line, sizeof(line), "NO GPS TAG ON THIS CONTACT");
    text(18, 223, line, C_MUTED, C_BG);
    if (c->protocol == ContactProtocol::Wifi && !c->isClient) {
      snprintf(line, sizeof(line), state.captureChannel ? "RESUME ALL-CHANNEL SCAN" : "HOLD CHANNEL %u / OBSERVE RECONNECTION", c->channel);
      button(12, 241, 456, 31, line, C_CYAN, state.captureChannel != 0);
    } else {
      snprintf(line, sizeof(line), "%lu ENCOUNTERS / %lu SESSIONS / %lu PLACES", (unsigned long)c->encounters, (unsigned long)c->sessions, (unsigned long)c->locations);
      text(18, 249, line, C_MUTED, C_BG);
    }
  }
}

void WardriverUI::drawLabGate(const AppState& state) {
  // Preserve the existing first-run acknowledgement and saved preference.
  textCenter(0, 20, 480, "FIGLICIOUS", C_TEXT, C_BG, 3);
  drawCyberFigNewton(240, 88, 2);
  textCenter(0, 128, 480, "AUTHORIZED LAB / FIG SIGNAL OPS", C_PINK, C_BG);
  button(18, 160, 444, 50, state.labCheckboxChecked ? "[X] LAB / AUTHORIZED USE CONFIRMED" : "[ ] I CONFIRM LAB / AUTHORIZED USE", C_CYAN, state.labCheckboxChecked);
  textCenter(18, 142, 444, "USE ONLY IN A LAB OR ON SYSTEMS YOU MAY ASSESS", C_MUTED, C_BG);
  button(130, 245, 220, 42, "CONFIRM AND CONTINUE", state.labCheckboxChecked ? C_CYAN : C_MUTED, state.labCheckboxChecked);
}

void WardriverUI::drawFrame(const AppState& state) {
  drawCyberBackdrop();
  if (!state.labAcknowledged) { drawLabGate(state); return; }
  drawChrome(state);
  if (petPanel_) drawPigotchi(state);
  else if (detail_) drawDetail(state);
  else switch (tab_) {
    case Tab::Hunt: drawHunt(state); break;
    case Tab::List: drawList(state, false); break;
    case Tab::Gps: drawGps(state); break;
    case Tab::Stats: drawStats(state); break;
    case Tab::Files: drawFiles(state); break;
    case Tab::Setup: drawSetup(state); break;
  }
  drawDock(state);
  if (state.notice[0] && static_cast<int32_t>(state.noticeUntilMs - frameMs_) > 0) {
    fillRect(8, 247, 464, 28, C_LINE);
    textCenter(12, 257, 456, state.notice, C_TEXT, C_LINE);
  }
}

bool WardriverUI::draw(const AppState& state, bool force) {
  if (!displayDetected_) return false;
  if (!spi_) return false;
  frameMs_ = millis();
  if (!force && !dirty_ && frameMs_ - lastDrawMs_ < 250) return false;
  if (state.labAcknowledged && !petPanel_ && !detail_) {
    if (tab_ == Tab::Hunt || tab_ == Tab::List) sortedCount_ = sortedContacts(state, sortedIds_);
    if (tab_ == Tab::Hunt) for (uint8_t i = 0; i < state.contactCount && i < kMaxContacts; ++i) {
      const auto& contact = state.contacts[i];
      radarPoint(contact, radarPoints_[i].x, radarPoints_[i].y);
      radarPoints_[i].color = frameMs_ - contact.lastSeenMs > kLiveMs ? C_MUTED : networkColor(contact);
    }
  }
  for (stripY_ = 0; stripY_ < kHeight; stripY_ += kStripHeight) {
    drawFrame(state);
    flushStrip();
    yield();
  }
  stripY_ = -1;
  dirty_ = false; lastDrawMs_ = frameMs_;
  return true;
}

void WardriverUI::flushStrip() {
#if defined(FIGLICIOUS_CYD28) || defined(FIGLICIOUS_NM_C5_CYD)
    const int16_t py = stripY_ * kPhysicalHeight / kHeight;
    constexpr int16_t scaledHeight = kStripHeight * kPhysicalHeight / kHeight;
    for (int16_t row = 0; row < scaledHeight; ++row) {
      const int16_t sourceRow = (py + row) * kHeight / kPhysicalHeight - stripY_;
      for (int16_t col = 0; col < kPhysicalWidth; ++col)
        strip_[row * kPhysicalWidth + col] = strip_[sourceRow * kWidth + col * kWidth / kPhysicalWidth];
    }
    addressWindow(0, py, kPhysicalWidth, scaledHeight);
    pushPixels(strip_, kPhysicalWidth * scaledHeight);
#else
    addressWindow(0, stripY_, kWidth, kStripHeight);
    pushPixels(strip_, kWidth * kStripHeight);
#endif
}

UiAction WardriverUI::handleTouch(uint16_t x, uint16_t y, uint32_t heldMs, const AppState& state) {
  if (x >= 480 || y >= 320) return UiAction::None;
  dirty_ = true;
  if (!state.labAcknowledged) {
    if (x >= 18 && x < 462 && y >= 160 && y < 210) return UiAction::ToggleLabCheck;
    if (x >= 130 && x < 350 && y >= 245 && y < 287 && state.labCheckboxChecked) return UiAction::ConfirmLabUse;
    return UiAction::None;
  }
  if (x < 42 && y < 40) { petPanel_ = !petPanel_; return UiAction::None; }
  if (y >= 284 && y < 314) {
    if (x >= 8 && x < 152) return UiAction::ToggleScanning;
    if (x >= 160 && x < 304) { filter_ = static_cast<Filter>((static_cast<uint8_t>(filter_) + 1) % 5); contactPage_ = 0; }
    if (x >= 312 && x < 472) { sort_ = static_cast<Sort>((static_cast<uint8_t>(sort_) + 1) % 4); contactPage_ = 0; }
    return UiAction::None;
  }
  if (y >= 43 && y < 73) {
    tab_ = static_cast<Tab>(x / 80); detail_ = false; petPanel_ = false; reconnectPanel_ = false; tattlePanel_ = false; contactPage_ = 0;
    return tab_ == Tab::Files ? UiAction::OpenSdBrowser : UiAction::None;
  }
  if (petPanel_) return UiAction::None;
  if (detail_) {
    const auto* contact = selectedContact(state);
    if (tattlePanel_ && contact) {
      if (y >= 81 && y < 109) {
        if (x >= 12 && x < 94) { tattlePanel_ = false; return UiAction::None; }
        if (x >= 326 && x < 468) { if (state.tattle.active) return UiAction::CancelTattle; tattlePanel_ = false; return UiAction::None; }
      }
      if (y >= 179 && y < 205 && !state.tattle.active) {
        int current = -1;
        for (uint8_t i = 0; i < state.labStationCount; ++i) if (!strcasecmp(state.labStations[i].bssid, contact->address) && !strcasecmp(state.labStations[i].address, reconnectStation_)) current = i;
        strcpy(reconnectStation_, "FF:FF:FF:FF:FF:FF");
        for (uint8_t i = current + 1; i < state.labStationCount; ++i) if (!strcasecmp(state.labStations[i].bssid, contact->address)) { strcpy(reconnectStation_, state.labStations[i].address); break; }
      }
      if (y >= 212 && y < 241 && !state.tattle.active) { if (x >= 12 && x < 234) return UiAction::StartTattleReveal; if (x >= 246 && x < 468) return UiAction::StartTattleReconnectWatch; }
      return UiAction::None;
    }
    if (y >= 81 && y < 109) {
      if (x >= 12 && x < 94) { detail_ = false; reconnectPanel_ = false; }
      if (x >= 102 && x < 318 && contact && (contact->protocol != ContactProtocol::Wifi || contact->isClient)) return UiAction::ToggleTrustedDevice;
      if (x >= 102 && x < 318 && contact && contact->protocol == ContactProtocol::Wifi && !contact->isClient) {
        reconnectPanel_ = !reconnectPanel_;
        if (reconnectPanel_ && !state.reconnectActive) return UiAction::MonitorSelectedWifi;
      }
      if (x >= 326 && x < 468) {
        if (reconnectPanel_) {
          if (!state.reconnectActive) { reconnectPanel_ = false; return UiAction::ResumeChannelScan; }
        } else if (contact && contact->protocol == ContactProtocol::Wifi && !contact->isClient) tattlePanel_ = true;
        else foxhunting_ = !foxhunting_;
      }
    }
    if (contact && contact->protocol == ContactProtocol::Wifi && !contact->isClient && x >= 12 && x < 468) {
      if (reconnectPanel_ && y >= 176 && y < 202 && !state.reconnectActive) {
        cycleReconnectScope(state, *contact);
        return UiAction::MonitorSelectedWifi;
      }
      if (reconnectPanel_ && y >= 207 && y < 238) {
        return UiAction::SendReconnectHandshake;
      }
      if (!reconnectPanel_ && !foxhunting_ && y >= 241 && y < 272) return state.captureChannel ? UiAction::ResumeChannelScan : UiAction::HoldWifiChannel;
    }
    return UiAction::None;
  }
  if (tab_ == Tab::Hunt || tab_ == Tab::List) {
    const bool compact = tab_ == Tab::Hunt;
    const int16_t left = compact ? 208 : 12;
    const uint8_t perPage = compact ? 3 : 4;
    uint8_t ids[kMaxContacts]; const uint8_t count = sortedContacts(state, ids);
    const uint8_t pages = std::max<int>(1, (count + perPage - 1) / perPage);
    contactPage_ = std::min<int>(contactPage_, pages - 1);
    if (y >= 242 && y < 272) {
      if (x >= left && x < left + 42 && contactPage_ > 0) --contactPage_;
      if (x >= 426 && x < 468 && contactPage_ + 1 < pages) ++contactPage_;
    } else if (x >= left && x < 468 && y >= 100 && y < 240) {
      const uint8_t row = (y - 100) / (compact ? 46 : 35);
      if (row < perPage && contactPage_ * perPage + row < count) selectContact(state.contacts[ids[contactPage_ * perPage + row]], heldMs >= 600);
    } else if (compact && x < 196 && y >= 94 && y <= 246) {
      int best = -1, distance = 15 * 15;
      for (uint8_t i = 0; i < state.contactCount; ++i) {
        const auto& c = state.contacts[i];
        int16_t cx, cy; radarPoint(c, cx, cy);
        const int d = (cx - x) * (cx - x) + (cy - y) * (cy - y);
        if (d < distance) { distance = d; best = i; }
      }
      if (best >= 0) selectContact(state.contacts[best], heldMs >= 600);
    }
  } else if (tab_ == Tab::Files) {
    if (x >= 354 && x < 468 && y >= 80 && y < 108) return UiAction::RetryStorage;
    if (y >= 242 && y < 272) {
      const uint8_t pages = std::max<int>(1, (state.sdEntryCount + 3) / 4);
      if (x >= 12 && x < 54 && filePage_ > 0) --filePage_;
      if (x >= 426 && x < 468 && filePage_ + 1 < pages) ++filePage_;
    }
  } else if (tab_ == Tab::Setup && x >= 12 && x < 468) {
    if (y >= 105 && y < 141) { detail_ = false; return UiAction::TogglePrivacyNomap; }
    if (y >= 149 && y < 185) return UiAction::ExportCsv;
    if (y >= 193 && y < 224) return UiAction::ToggleWebUi;
  }
  return UiAction::None;
}

void WardriverUI::drawCalibrationTarget(uint8_t index, uint8_t total,
                                        uint16_t targetX, uint16_t targetY) {
  if (!spi_) return;
  fillScreen(C_BG);
  fillRect(0, 0, kWidth, 43, C_PANEL_DARK);
  text(18, 9, "TOUCH CALIBRATION", C_GOLD, C_PANEL_DARK, 2, 440);
  char line[40]; snprintf(line, sizeof(line), "POINT %u OF %u", index + 1, total);
  textCenter(16, 70, 448, line, C_TEXT, C_BG, 2);
  const int16_t x = targetX, y = targetY;
  drawCircle(x, y, 15, C_GOLD);
  drawCircle(x, y, 7, C_CYAN);
  drawLine(x - 22, y, x + 22, y, C_TEXT);
  drawLine(x, y - 22, x, y + 22, C_TEXT);
  textCenter(18, 208, 444, "TAP THE CENTER OF THE CROSSHAIR", C_MUTED, C_BG, 1);
  dirty_ = true;
}

void WardriverUI::drawCalibrationError() {
  if (!spi_) return;
  fillScreen(C_BG);
  fillRect(0, 0, kWidth, 45, C_PANEL_DARK);
  text(18, 12, "TOUCH CALIBRATION FAILED", C_RED, C_PANEL_DARK, 2, 440);
  textCenter(20, 115, 440, "NO CALIBRATION WAS SAVED", C_TEXT, C_BG, 1);
  textCenter(20, 145, 440, "CHECK TOUCH CS / SPI CONNECTIONS", C_AMBER, C_BG, 1);
  textCenter(20, 174, 440, "RESTART TO TRY THE FOUR POINTS AGAIN", C_MUTED, C_BG, 1);
  dirty_ = true;
}

