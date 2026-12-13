#pragma once

#include <stdint.h>

// Firmware-wide data contract. Values are populated only by hardware-backed
// services; zeroed/unavailable fields mean there is no current observation.
constexpr uint8_t kMaxContacts = 100;
constexpr uint8_t kMaxSdEntries = 16;

enum class ContactProtocol : uint8_t { Wifi = 0, Ble = 1 };
enum class WifiSecurity : uint8_t { Unknown = 0, Open, Wep, Wpa, Wpa2, Wpa3, Enterprise };
enum class ReconnectScope : uint8_t { Channel = 0, Ap = 1, Client = 2 };

struct ContactObservation {
  ContactProtocol protocol = ContactProtocol::Wifi;
  char name[33] = {};
  char address[18] = {};
  bool isClient = false;
  bool hiddenSsid = false, ssidResolved = false;
  char ssidEvidence[24] = {};
  bool apTimerSeen = false;
  uint64_t advertisedTsfUs = 0;
  uint32_t tsfObservedMs = 0;
  char parentBssid[18] = {};
  char deviceName[65] = {}, ipAddress[16] = {};
  char nameSource[16] = {}, ipSource[16] = {};
  bool clientFactsLoaded = false;
  int8_t rssiDbm = -127;
  uint8_t channel = 0;
  WifiSecurity security = WifiSecurity::Unknown;
  uint16_t sightings = 0;
  uint32_t lastSeenMs = 0;
  uint32_t firstSeenMs = 0;
  int8_t bestRssiDbm = -127;
  char observedUtc[20] = {};
  bool hasLocation = false;
  double latitude = 0.0;
  double longitude = 0.0;
  uint32_t encounters = 0, sessions = 0, locations = 0;
  bool trusted = false, review = false;
  bool starred = false, ouiWatched = false, pmkidObserved = false, fullHandshakeObserved = false;
  uint8_t handshakeMask = 0;
};

struct GpsState {
  bool receiverConfigured = false;
  bool receiverDetected = false;
  bool hasFix = false;
  double latitude = 0.0;
  double longitude = 0.0;
  float speedKmh = 0.0f;
  float courseDegrees = 0.0f;
  float hdop = 0.0f;
  uint8_t satellites = 0;
  uint32_t lastSentenceMs = 0;
  uint32_t lastFixMs = 0;
  char utcDate[11] = {};
  char utcTime[9] = {};
  float altitudeMeters = 0.0f;
  bool utcValid = false;
  uint32_t utcEpochSeconds = 0;
  uint16_t utcFractionMs = 0;
  uint32_t utcUpdatedMs = 0;
};

struct SdEntry {
  char name[64] = {};
  uint32_t size = 0;
  bool isDirectory = false;
};

constexpr uint8_t kMaxLabStations = 24;
struct LabStation {
  char bssid[18] = {};
  char address[18] = {};
  uint32_t lastSeenMs = 0;
};

struct TattleEvidence {
  char ssid[33] = {}, ssidHex[65] = {}, frameType[24] = {};
  char capture[40] = {}, utc[36] = {};
  uint32_t packet = 0, uptimeMs = 0;
  bool hasLocation = false;
  double latitude = 0, longitude = 0;
};
struct ReconnectObservation {
  char address[18] = {};
  uint16_t requests = 0, responses = 0, rejects = 0;
  uint16_t lastStatus = 0;
  uint32_t traffic = 0, eapol = 0;
};
struct TattleState {
  bool active = false, completed = false, cancelled = false, failed = false, wasHidden = false;
  bool reconnectWatch = false, apReturned = false;
  bool timerSeen = false, timerResetObserved = false;
  uint64_t lastApTimerUs = 0;
  char bssid[18] = {}, client[18] = {}, ssid[33] = {}, logPath[40] = {}, outcome[80] = {};
  uint8_t channel = 0, evidenceCount = 0, clientCount = 0;
  uint32_t startedMs = 0, durationMs = 0, lastBeaconMs = 0, longestGapMs = 0;
  uint32_t frames = 0, beacons = 0, eapol = 0;
  TattleEvidence evidence[8];
  ReconnectObservation clients[24];
};

struct AppState {
  GpsState gps;
  bool scanningEnabled = false;
  bool bleScanFailed = false;
  uint32_t runStartedMs = 0;
  uint32_t observations = 0;
  uint32_t loggedRows = 0;
  uint32_t unlocatedRows = 0;
  uint32_t cacheEvictions = 0;
  float distanceMeters = 0.0f;
  bool logWriteFailed = false;
  char logPath[40] = {};
  char notice[64] = {};
  uint32_t noticeUntilMs = 0;
  bool batteryAvailable = false;
  uint8_t batteryPercent = 0;
  bool chargingKnown = false;
  bool charging = false;
  bool sdAvailable = false;
  uint64_t sdTotalBytes = 0;
  uint64_t sdUsedBytes = 0;
  uint8_t sdEntryCount = 0;
  SdEntry sdEntries[kMaxSdEntries];
  bool wifiReady = false;
  char observerMac[18] = {};
  bool headless = false;
  bool webEnabled = false, webConnected = false, webProvisioning = false;
  char webSsid[33] = {}, webUrl[48] = {}, webKey[21] = {}, webStatus[64] = {};
  bool historyReady = false, historyLoading = false, historyWriteFailed = false, historyFull = false;
  uint32_t knownDevices = 0, repeatDevices = 0, reviewDevices = 0, historyRevision = 0;
  char pigMood[16] = "sleepy", pigMessage[64] = "Ready when you are.";
  uint16_t pigLevel = 1;
  bool wifiScanInProgress = false;
  bool wifiScanFailed = false;
  bool bleAvailable = false;
  bool bleScanInProgress = false;
  bool honorNomap = true;
  bool labAcknowledged = false;
  bool labCheckboxChecked = false;
  uint32_t scanCount = 0;
  bool captureReady = false;
  bool captureActive = false;
  bool captureWriteFailed = false;
  uint32_t capturedFrames = 0;
  uint8_t lastRxChannel = 0;
  uint32_t lastRxMs = 0;
  uint32_t captureDropped = 0;
  uint32_t captureTruncated = 0;
  uint32_t captureEapol = 0;
  uint32_t capturePmkids = 0;
  uint8_t captureChannel = 0;
  char capturePath[40] = {};
  char captureIndexPath[40] = {};
  uint8_t labStationCount = 0;
  TattleState tattle;
  LabStation labStations[kMaxLabStations];
  bool reconnectActive = false;
  char reconnectSsid[33] = {};
  char reconnectBssid[18] = {};
  char reconnectStation[18] = {};  // broadcast is FF:FF:FF:FF:FF:FF
  ReconnectScope reconnectScope = ReconnectScope::Ap;
  uint8_t reconnectChannel = 0;
  uint8_t reconnectAccepted = 0;
  uint8_t reconnectAttempts = 0;
  bool reconnectCollectHandshake = false;
  char reconnectLogPath[40] = {}, reconnectOutcome[64] = {};
  bool pmkidProbeActive = false;
  char pmkidProbeStation[18] = {};
  uint32_t pmkidProbeFinds = 0;
  bool monitoringActive = false;
  char monitorSsid[33] = {};
  char monitorBssid[18] = {};
  char monitorStation[18] = {};
  ReconnectScope monitorScope = ReconnectScope::Ap;
  char watchedOuis[128] = {};
  uint32_t monitorSession = 0;
  uint32_t monitorFrames = 0;
  uint32_t monitorEapol = 0;
  uint32_t monitorPmkids = 0;
  uint32_t monitorKeyFrames[4] = {};
  bool monitorApEstimateAvailable = false;
  double monitorApLatitude = 0, monitorApLongitude = 0;
  int8_t monitorApEstimateRssi = -127;
  uint8_t contactCount = 0;
  ContactObservation contacts[kMaxContacts];
  bool touchCalibrated = false;
  bool beepAvailable = false;
  bool beepEnabled = true;
  bool beepMuted = false;
  bool bluetoothEnabled = false, bluetoothConnected = false, bluetoothPinVisible = false;
  uint32_t bluetoothPasskey = 0;
  uint32_t newNetworkEvents = 0, webVisitEvents = 0, ouiAlertEvents = 0;
  uint32_t ouiAlertUntilMs = 0;
  char ouiAlertLabel[32] = {};
  bool vibrationAvailable = false;
};

enum class UiAction : uint8_t {
  None = 0,
  OpenHome,
  OpenWardrive,
  OpenSdBrowser,
  OpenSdFile,
  StartPassiveScan,
  ToggleScanning,
  RetryStorage,
  OpenGpsDiagnostics,
  ExportCsv,
  TogglePrivacyNomap,
  HoldWifiChannel,
  ResumeChannelScan,
  SendReconnectBurst,
  SendReconnectHandshake,
  MonitorSelectedWifi,
  ProbeSelectedPmkid,
  ToggleTrustedDevice,
  ToggleWebUi,
  StartTattleReveal,
  StartTattleReconnectWatch,
  CancelTattle,
  ToggleLabCheck,
  ConfirmLabUse,
  SetCueSilent,
  SetCueBeep,
  SetCueVibration,
  SetCueBoth
};

