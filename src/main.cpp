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
#include "hardware_profile.h"
#include "little_pig_ui.h"
#include "button_input.h"
#include "piezo_feedback.h"
#include "active_probe_timing.h"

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
LittlePigUI littleUi;
ButtonInput buttonInput;
PiezoFeedback piezo;
HardwareSerial gpsUart(1);
Preferences prefs;
BLEScan *bleScan = nullptr;
TouchCalibration touchCalibration;

char nmeaLine[128] = {};
size_t nmeaLength = 0;
bool wifiScanPending = false;
std::atomic<bool> bleResultsReady{false};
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
uint32_t piezoToneUntil = 0;
uint32_t activePrepareAt = 0;
bool activeRadioPrepared = false;
ActiveProbeTiming activeProbeTiming;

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
  SPI.beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
  digitalWrite(pins.touchCs, LOW);
  SPI.transfer(command);
  const uint16_t value = static_cast<uint16_t>(SPI.transfer(0x00)) << 8;
  const uint16_t low = SPI.transfer(0x00);
  digitalWrite(pins.touchCs, HIGH);
  SPI.endTransaction();
  return ((value | low) >> 3) & 0x0FFF;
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
  const auto band = channel ? (channel <= 14 ? WIFI_BAND_MODE_2G_ONLY : WIFI_BAND_MODE_5G_ONLY) : WIFI_BAND_MODE_AUTO;
  esp_err_t result = esp_wifi_set_band_mode(band);
  if (result == ESP_OK && channel) result = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  return result;
}

void selectMonitorTarget() {
  if (app.reconnectActive) { notice("STOP THE CURRENT TEST FIRST"); return; }
  ContactObservation contact; char station[18];
  if (!ui.selectedWifiTarget(app, contact, station)) { notice("SELECT A WIFI AP WITH A KNOWN CHANNEL"); return; }
  const bool changed = !app.monitoringActive || strcasecmp(app.monitorBssid, contact.address) || strcasecmp(app.monitorStation, station);
  if (!changed) return;
  PacketCapture::stop(app);  // finish the old target's file pair before switching
  app.monitoringActive = true;
  strlcpy(app.monitorSsid, strcasecmp(contact.name, contact.address) ? contact.name : "", sizeof(app.monitorSsid));
  strlcpy(app.monitorBssid, contact.address, sizeof(app.monitorBssid));
  strlcpy(app.monitorStation, station, sizeof(app.monitorStation));
  ++app.monitorSession;
  app.monitorFrames = app.monitorEapol = app.monitorPmkids = 0;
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
  bool ok = file.println("WigleWifi-1.4,appRelease=1.0,model=XIAO-ESP32-C5,release=1.0,device=PIG-licious,display=ST7796,board=XIAO,brand=PIG-licious") > 0;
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

void requestActiveScan() {
  if (!app.labAcknowledged || !app.scanningEnabled || !app.wifiReady || app.historyLoading || PigWeb::connecting() || wifiScanPending || app.bleScanInProgress || app.captureChannel || app.reconnectActive) return;
  lastScanRequest = millis();
  // Active probe discovery plus show_hidden complements the promiscuous-frame
  // SSID evidence parser without raw frame injection or non-stock radio APIs.
  const int16_t result = WiFi.scanNetworks(true, true, false, kWifiDwellMs, app.tattle.active ? app.tattle.channel : 0);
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
  if (!bleScan || !app.scanningEnabled || !app.labAcknowledged || app.captureChannel || app.reconnectActive || app.tattle.active) return;
  bleResultsReady.store(false);
  app.bleScanInProgress = true;
  bleStartedMs = millis();
  app.bleScanFailed = !bleScan->start(kBleScanSeconds, [](BLEScanResults) {
    // BLE task only signals completion. UI, GPS and SD stay on the main task.
    bleResultsReady.store(true, std::memory_order_release);
  }, false);
  if (app.bleScanFailed) app.bleScanInProgress = false;
}

void pollBleScan() {
  if (!app.bleScanInProgress) return;
  if (!bleResultsReady.exchange(false, std::memory_order_acquire)) {
    if (millis() - bleStartedMs > 12000) {
      bleScan->stop();
      app.bleScanFailed = true;
      // stop() delivers the completion callback on successful cancellation.
    }
    return;
  }
  BLEScanResults* results = bleScan->getResults();
  if (results && app.scanningEnabled) for (int i = 0; i < results->getCount(); ++i) {
    auto device = results->getDevice(i);
    const String address = device.getAddress().toString(), name = device.getName();
    const int index = upsertContact(ContactProtocol::Ble, name.c_str(), address.c_str(), device.getRSSI(), 0, WifiSecurity::Unknown);
    if (index >= 0) appendObservation(app.contacts[index]);
    pollGps();
  }
  bleScan->clearResults();
  app.bleScanInProgress = false;
  lastScanRequest = millis();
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
    startBleScan();
    return;
  }
  app.wifiScanFailed = false;
  if (app.scanningEnabled) processWifiResults(result);
  WiFi.scanDelete();
  ++app.scanCount;
  startBleScan();
}

void loadPreferences() {
  prefs.begin(kPreferencesNamespace, true);
  app.honorNomap = prefs.getBool("nomap", true);
  app.labAcknowledged = prefs.getBool("labok", false);
  cueMode = prefs.getUChar("cue", 0);
  app.beepEnabled = prefs.getBool("beep-on", true);
  app.beepMuted = prefs.getBool("beep-mute", false);
  prefs.end();
  piezo.configure(app.beepEnabled, app.beepMuted);
  app.labCheckboxChecked = false;
}

void saveLabAcknowledgement() {
  prefs.begin(kPreferencesNamespace, false);
  prefs.putBool("labok", true);
  prefs.end();
  app.labAcknowledged = true;
}

void prunePrivacyExcluded();

const ContactObservation* activeProbeTarget() {
  for (uint8_t i = 0; i < app.contactCount; ++i) {
    const auto& contact = app.contacts[i];
    if (contact.protocol == ContactProtocol::Wifi && !contact.isClient && !strcasecmp(contact.address, app.reconnectBssid)) return &contact;
  }
  return nullptr;
}

bool parseMac(const char* value, uint8_t out[6]) {
  unsigned bytes[6];
  if (!value || sscanf(value, "%02x:%02x:%02x:%02x:%02x:%02x", &bytes[0], &bytes[1], &bytes[2], &bytes[3], &bytes[4], &bytes[5]) != 6) return false;
  for (uint8_t i = 0; i < 6; ++i) out[i] = static_cast<uint8_t>(bytes[i]);
  return true;
}

void finishActiveProbe(bool cancelled) {
  WiFi.disconnect(false, false);
  activeProbeTiming.stop();
  if (app.sdAvailable) {
    const bool exists = SD.exists("/reconnect-tests.csv");
    File log = SD.open("/reconnect-tests.csv", FILE_APPEND);
    if (log) {
      if (!exists) log.println("uptime_ms,mode,ssid,bssid,attempts,eapol,pmkids,m1,m2,m3,m4,outcome");
      log.printf("%lu,%s,\"%s\",%s,%u,%lu,%lu,%lu,%lu,%lu,%lu,%s\n",
                 static_cast<unsigned long>(millis()), app.reconnectCollectHandshake ? "handshake" : "pmkid",
                 app.reconnectSsid, app.reconnectBssid, app.reconnectAttempts,
                 static_cast<unsigned long>(app.monitorEapol), static_cast<unsigned long>(app.pmkidProbeFinds),
                 static_cast<unsigned long>(app.monitorKeyFrames[0]), static_cast<unsigned long>(app.monitorKeyFrames[1]),
                 static_cast<unsigned long>(app.monitorKeyFrames[2]), static_cast<unsigned long>(app.monitorKeyFrames[3]),
                 cancelled ? "cancelled" : "completed");
      log.close();
    }
  }
  if (cancelled) snprintf(app.activeProbeOutcome, sizeof(app.activeProbeOutcome), "Cancelled after %u attempt(s)", app.reconnectAttempts);
  else snprintf(app.activeProbeOutcome, sizeof(app.activeProbeOutcome), "Completed: %lu EAPOL / %lu PMKID",
                static_cast<unsigned long>(app.monitorEapol), static_cast<unsigned long>(app.pmkidProbeFinds));
  PacketCapture::stop(app);
  app.reconnectActive = app.pmkidProbeActive = false;
  app.reconnectCollectHandshake = false;
  app.activeProbeStartedMs = 0; app.captureChannel = 0; app.monitoringActive = false;
  activeRadioPrepared = false; setCaptureChannel(0); app.scanningEnabled = true;
  notice(cancelled ? "ACTIVE TEST CANCELLED / SCANNING RESUMED" : "ACTIVE TEST COMPLETE / RESULTS LOGGED");
}

void startRequestedActiveProbe() {
  const ContactObservation* target = activeProbeTarget();
  app.activeProbeRequested = false;
  if (!app.labAcknowledged || !target || !target->channel || !target->name[0] || target->hiddenSsid ||
      !app.sdAvailable || app.captureWriteFailed || app.historyLoading || app.tattle.active || app.reconnectActive) {
    app.reconnectBssid[0] = 0; notice("ACTIVE TEST NEEDS VISIBLE WPA AP + SD + LAB CONFIRM"); return;
  }
  if (target->security == WifiSecurity::Open || target->security == WifiSecurity::Wep) {
    app.reconnectBssid[0] = 0; notice("ACTIVE TEST REQUIRES WPA/WPA2/WPA3 TARGET"); return;
  }
  if (app.webEnabled) PigWeb::toggle(app);  // association test owns the station interface
  if (wifiScanPending) esp_wifi_scan_stop();
  if (app.bleScanInProgress && bleScan) bleScan->stop();
  PacketCapture::stop(app);
  strlcpy(app.reconnectSsid, target->name, sizeof(app.reconnectSsid));
  app.reconnectChannel = target->channel;
  app.reconnectCollectHandshake = app.activeProbeHandshake;
  app.reconnectAttempts = 0; app.reconnectAccepted = 0;
  app.monitorEapol = app.monitorPmkids = app.pmkidProbeFinds = 0;
  memset(app.monitorKeyFrames, 0, sizeof(app.monitorKeyFrames));
  strlcpy(app.monitorSsid, target->name, sizeof(app.monitorSsid));
  strlcpy(app.monitorBssid, target->address, sizeof(app.monitorBssid));
  strlcpy(app.monitorStation, app.observerMac, sizeof(app.monitorStation));
  strlcpy(app.pmkidProbeStation, app.observerMac, sizeof(app.pmkidProbeStation));
  app.reconnectActive = app.pmkidProbeActive = app.monitoringActive = app.scanningEnabled = true;
  app.captureChannel = target->channel; app.activeProbeStartedMs = 0;
  activePrepareAt = millis(); activeRadioPrepared = false;
  notice(app.reconnectCollectHandshake ? "PREPARING BOUNDED HANDSHAKE ATTEMPT" : "PREPARING BOUNDED PMKID ATTEMPT");
}

void pollActiveProbe() {
  if (app.activeProbeRequested && !app.reconnectActive) startRequestedActiveProbe();
  if (!app.reconnectActive) return;
  if (wifiScanPending || app.bleScanInProgress) {
    if (millis() - activePrepareAt > 3000) finishActiveProbe(true);
    return;
  }
  if (!activeRadioPrepared) {
    if (setCaptureChannel(app.reconnectChannel) != ESP_OK) { finishActiveProbe(true); return; }
    activeRadioPrepared = true;
    return;  // PacketCapture::poll enables capture on the next loop.
  }
  if (!app.captureActive) {
    if (app.captureWriteFailed || millis() - activePrepareAt > 5000) finishActiveProbe(true);
    return;
  }
  if (!app.activeProbeStartedMs) {
    app.activeProbeStartedMs = millis();
    activeProbeTiming.begin(app.reconnectCollectHandshake, millis());
  }
  if (activeProbeTiming.attemptDue(millis())) {
    uint8_t bssid[6];
    if (!parseMac(app.reconnectBssid, bssid)) { finishActiveProbe(true); return; }
    WiFi.disconnect(false, false);
    WiFi.begin(app.reconnectSsid, "PIGlicious-Invalid-Lab-Probe-Key", app.reconnectChannel, bssid, true);
    activeProbeTiming.attempted(millis()); app.reconnectAttempts = activeProbeTiming.attempts();
  }
  if (activeProbeTiming.expired(millis())) finishActiveProbe(false);
}

void queueSelectedActiveProbe(bool handshake) {
  if (app.reconnectActive) { finishActiveProbe(true); return; }
  ContactObservation contact; char station[18];
  if (!ui.selectedWifiTarget(app, contact, station)) { notice("SELECT A VISIBLE WPA AP FIRST"); return; }
  strlcpy(app.reconnectBssid, contact.address, sizeof(app.reconnectBssid));
  app.activeProbeHandshake = handshake; app.activeProbeRequested = true;
}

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
      if (app.reconnectActive) { finishActiveProbe(true); break; }
      if (app.tattle.active) { TattleTale::cancel(app, "Stopped by operator"); app.scanningEnabled = false; PacketCapture::stop(app); break; }
      app.scanningEnabled = !app.scanningEnabled;
      tripAnchored = false;
      if (app.scanningEnabled) requestActiveScan();
      else if (app.bleScanInProgress) bleScan->stop();
      if (!app.scanningEnabled) { PacketCapture::stop(app); app.monitoringActive = false; }
      break;
    case UiAction::StartPassiveScan:
      app.scanningEnabled = true;
      requestActiveScan();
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
    case UiAction::ProbeSelectedPmkid:
      queueSelectedActiveProbe(false);
      break;
    case UiAction::SendReconnectHandshake:
      queueSelectedActiveProbe(true);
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
      if (!TattleTale::start(app, contact.address, !strcmp(client, "FF:FF:FF:FF:FF:FF") ? "" : client, action == UiAction::StartTattleReveal ? 60 : 180, action == UiAction::StartTattleReconnectWatch)) notice("RESUME SCANNING / CHECK SD BEFORE TATTLE TALE");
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
      prefs.begin(kPreferencesNamespace, false);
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
    prefs.begin(kPreferencesNamespace, false);
    prefs.putUChar("cue", cueMode);
    prefs.end();
  }
}

void initializeRadios() {
  // Station mode with no connection; discovery uses the stock active scan API.
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  app.wifiReady = WiFi.mode(WIFI_STA);
  if (app.wifiReady) {
    esp_wifi_set_storage(WIFI_STORAGE_RAM); esp_wifi_set_ps(WIFI_PS_NONE);
    uint8_t mac[6];
    if (esp_wifi_get_mac(WIFI_IF_STA, mac) == ESP_OK) {
      snprintf(app.observerMac, sizeof(app.observerMac), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    } else app.wifiReady = false;
  }

  // Active BLE discovery requests scan responses; Classic Bluetooth is not available on C5.
  BLEDevice::init("");
  bleScan = BLEDevice::getScan();
  if (bleScan) {
    bleScan->setActiveScan(true);
    bleScan->setInterval(160);
    bleScan->setWindow(80);
    app.bleAvailable = true;
  }
}

void initializeGps() {
  app.gps.receiverConfigured = true;
  gpsUart.begin(kGpsBaud, SERIAL_8N1, pins.gpsRx, pins.gpsTx);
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
#endif
}

void refreshUi() {
  if (app.headless) return;
  if (millis() - lastUiDraw < kUiRefreshMs) return;
  lastUiDraw = millis();
#if defined(FIGLICIOUS_LITTLE_PIG)
  littleUi.draw(app);
#else
  ui.draw(app);
#endif
}

void pollTouch() {
#if defined(FIGLICIOUS_LITTLE_PIG)
  return;
#else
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

void savePiezoSettings() {
  prefs.begin(kPreferencesNamespace, false);
  prefs.putBool("beep-on", app.beepEnabled);
  prefs.putBool("beep-mute", app.beepMuted);
  prefs.end();
}

void pollButton() {
#if defined(FIGLICIOUS_LITTLE_PIG)
  const ButtonEvent event = buttonInput.update(digitalRead(pins.button) == LOW, millis());
  if (event == ButtonEvent::None) return;
  if (event == ButtonEvent::ShortPress) {
    littleUi.nextPage(); piezo.cue(0);
  } else if (event == ButtonEvent::DoublePress) {
    piezo.toggleMuted(); app.beepMuted = piezo.muted(); savePiezoSettings();
    if (!app.beepMuted) piezo.cue(1);
  } else if (event == ButtonEvent::SettingsHold) {
    littleUi.openSettings(); piezo.cue(1);
  } else if (littleUi.page() == LittlePigUI::Page::Settings) {
    piezo.setEnabled(!piezo.enabled()); app.beepEnabled = piezo.enabled(); savePiezoSettings();
    if (app.beepEnabled) piezo.cue(1);
  } else {
    handleUiAction(UiAction::ToggleScanning); piezo.cue(app.scanningEnabled ? 1 : 2);
  }
  littleUi.draw(app, true); lastUiDraw = millis();
#endif
}

void pollPiezo() {
#if defined(FIGLICIOUS_LITTLE_PIG)
  if (!app.beepAvailable || millis() < piezoToneUntil) return;
  PiezoTone next;
  if (piezo.next(next)) { tone(pins.buzzer, next.frequency, next.durationMs); piezoToneUntil = millis() + next.durationMs + 15; }
#endif
}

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
  Serial.printf("PIG-licious %s / %s / XiaoC5 active discovery beta\n", PIG_VERSION, kDeviceLabel);
  delay(50);
  loadPreferences();
  initializeSharedBusPins();
#if defined(FIGLICIOUS_LITTLE_PIG)
  app.headless = !littleUi.begin(Wire, pins);
  Serial.println(app.headless ? "No OLED detected / headless mode" : "SSD1306 OLED detected at 0x3C");
  pinMode(pins.button, INPUT_PULLUP); buttonInput.reset(digitalRead(pins.button) == LOW, millis());
  pinMode(pins.buzzer, OUTPUT); digitalWrite(pins.buzzer, LOW); app.beepAvailable = true;
  littleUi.draw(app, true);
#else
  app.headless = !ui.begin(SPI, pins);
  Serial.println(app.headless ? "No display detected / headless mode" : "ST7796 display detected");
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
  if (pins.touchCs >= 0) { pinMode(pins.touchCs, OUTPUT); digitalWrite(pins.touchCs, HIGH); }

#if !defined(FIGLICIOUS_LITTLE_PIG)
  if (!app.headless && !loadTouchCalibration()) {
    if (!calibrateTouch()) {
      ui.drawCalibrationError();
      app.headless = true;
      Serial.println("Touch calibration failed / headless mode");
    }
  }
#endif

  if (app.headless && !app.webEnabled) PigWeb::toggle(app);
  app.runStartedMs = millis();
#if defined(FIGLICIOUS_LITTLE_PIG)
  littleUi.draw(app, true);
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
  TattleTale::poll(app);
  pollWifiScan();
  pollBleScan();
  pollActiveProbe();
  pollTouch();
  pollButton();
  pollPiezo();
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
  if (app.scanningEnabled && !app.captureChannel && !app.reconnectActive && !wifiScanPending && !app.bleScanInProgress && millis() - lastScanRequest >= 500) requestActiveScan();
  if (millis() - lastLogRefresh > kLogRefreshMs) {
    lastLogRefresh = millis();
    if (app.sdAvailable) refreshSdDirectory();
  }
  refreshUi();
  delay(4);
}

