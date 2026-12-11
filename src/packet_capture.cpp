#include "packet_capture.h"
#include "wifi_frame.h"
#include "contact_store.h"
#include "client_facts.h"
#include "tattle_tale.h"
#include "handshake_evidence.h"

#include <Arduino.h>
#include <SD.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>
#include <atomic>
#include <time.h>

namespace PacketCapture {
namespace {
#if defined(FIGLICIOUS_CYD28)
constexpr size_t kSnaplen = 4096;   // ESP32 sig_len is 12 bits; keep the no-PSRAM queue small.
#else
constexpr size_t kSnaplen = 16384;  // full C5 MPDU length (14-bit dump_len)
#endif
constexpr uint32_t kFreshMs = 4000;
struct Anchor {
  uint64_t sampledUs = 0, utcUs = 0;
  uint32_t fixAgeMs = 0, utcAgeMs = 0;
  uint32_t fixId = 0;
  bool hasFix = false, hasUtc = false;
  double latitude = 0, longitude = 0;
};
struct Frame {
  uint64_t uptimeUs = 0, timestampUs = 0;
  double latitude = 0, longitude = 0;
  uint32_t fixAgeMs = 0;
  uint32_t fixId = 0;
  uint16_t length = 0, originalLength = 0;
  uint8_t channel = 0;
  int8_t rssi = -127;
  bool hasFix = false, hasUtc = false;
  uint8_t bytes[kSnaplen];
};
// Single Wi-Fi-task producer and main-task consumer. SD/SPI is main-task only.
Frame* queue = nullptr;
unsigned queueSlots = 0;
std::atomic<unsigned> head{0}, tail{0};
std::atomic<bool> accepting{false};
std::atomic<uint32_t> dropped{0};
portMUX_TYPE anchorMux = portMUX_INITIALIZER_UNLOCKED;
Anchor anchor;
File pcap, indexFile;
uint32_t nextFile = 1, packetNumber = 0, lastFlushMs = 0;
bool fileUtc = false;
struct NetworkName {
  char bssid[18] = {}, name[33] = {}, hex[65] = {};
  char ssidEvidence[24] = {};
  bool hiddenObserved = false;
  bool hasEstimate = false, estimateHasUtc = false;
  double latitude = 0, longitude = 0;
  int8_t estimateRssi = -127;
  uint32_t fixes = 0, lastFixId = 0, estimateFixAgeMs = 0;
  uint64_t estimateUptimeUs = 0, estimateUtcUs = 0;
};
NetworkName names[64];
uint8_t nextName = 0;
struct ExchangeRecord {
  char bssid[18] = {}, station[18] = {};
  HandshakeEvidence evidence;
  uint32_t lastMs = 0;
};
ExchangeRecord exchanges[24];

bool completeExchange(const WifiFrame::Info& info, uint32_t nowMs) {
  if (!info.keyMessage || !info.bssid[0] || !info.station[0]) return false;
  ExchangeRecord* chosen = nullptr;
  for (auto& item : exchanges) {
    if (!strcasecmp(item.bssid, info.bssid) && !strcasecmp(item.station, info.station)) { chosen = &item; break; }
    if (!chosen && !item.bssid[0]) chosen = &item;
  }
  if (!chosen) {
    chosen = &exchanges[0];
    for (auto& item : exchanges) if (nowMs - item.lastMs > nowMs - chosen->lastMs) chosen = &item;
  }
  if (strcasecmp(chosen->bssid, info.bssid) || strcasecmp(chosen->station, info.station)) {
    *chosen = ExchangeRecord{};
    strlcpy(chosen->bssid, info.bssid, sizeof(chosen->bssid));
    strlcpy(chosen->station, info.station, sizeof(chosen->station));
  }
  chosen->lastMs = nowMs;
  return chosen->evidence.observe(info.keyMessage, info.replayCounter, nowMs);
}

void receive(void* buffer, wifi_promiscuous_pkt_type_t type) {
  if (!accepting.load(std::memory_order_acquire) || !buffer || type == WIFI_PKT_MISC) return;
  const auto* packet = static_cast<const wifi_promiscuous_pkt_t*>(buffer);
#if defined(FIGLICIOUS_CYD28)
  // ESP32 sig_len includes the four-byte FCS, which the PCAP omits.
  const unsigned length = packet->rx_ctrl.sig_len >= 4 ? packet->rx_ctrl.sig_len - 4 : 0;
#else
  const unsigned length = packet->rx_ctrl.dump_len;
#endif
  if (packet->rx_ctrl.rx_state || length < 10) { dropped.fetch_add(1, std::memory_order_relaxed); return; }
  const unsigned write = head.load(std::memory_order_relaxed);
  const unsigned next = (write + 1) % queueSlots;
  if (next == tail.load(std::memory_order_acquire)) { dropped.fetch_add(1, std::memory_order_relaxed); return; }
  Frame& frame = queue[write];
  frame.uptimeUs = esp_timer_get_time();
  Anchor snapshot;
  portENTER_CRITICAL(&anchorMux); snapshot = anchor; portEXIT_CRITICAL(&anchorMux);
  const uint64_t elapsed = frame.uptimeUs >= snapshot.sampledUs ? frame.uptimeUs - snapshot.sampledUs : 0;
  frame.hasUtc = snapshot.hasUtc && snapshot.utcAgeMs + elapsed / 1000 <= kFreshMs;
  frame.timestampUs = frame.hasUtc ? snapshot.utcUs + elapsed : frame.uptimeUs;
  frame.fixAgeMs = snapshot.fixAgeMs + elapsed / 1000;
  frame.hasFix = snapshot.hasFix && frame.fixAgeMs <= kFreshMs;
  frame.fixId = snapshot.fixId;
  frame.latitude = snapshot.latitude; frame.longitude = snapshot.longitude;
  frame.length = length > kSnaplen ? kSnaplen : length;
  frame.originalLength = length;
  frame.channel = packet->rx_ctrl.channel;
  frame.rssi = packet->rx_ctrl.rssi;
  memcpy(frame.bytes, packet->payload, frame.length);
  head.store(next, std::memory_order_release);
}

bool write32(File& file, uint32_t value) {
  const uint8_t bytes[] = {uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24)};
  return file.write(bytes, sizeof(bytes)) == sizeof(bytes);
}
void closeFiles() {
  if (pcap) { pcap.flush(); pcap.close(); }
  if (indexFile) { indexFile.flush(); indexFile.close(); }
}
void fail(AppState& state) {
  accepting.store(false, std::memory_order_release);
  esp_wifi_set_promiscuous(false);
  state.captureActive = false; state.captureWriteFailed = true;
  closeFiles();
}
bool openFiles(AppState& state, bool utc) {
  closeFiles();
  bool available = false;
  for (; nextFile < 100000; ++nextFile) {
    snprintf(state.capturePath, sizeof(state.capturePath), "/capture-%05lu.pcap", (unsigned long)nextFile);
    snprintf(state.captureIndexPath, sizeof(state.captureIndexPath), "/capture-%05lu.csv", (unsigned long)nextFile);
    if (!SD.exists(state.capturePath) && !SD.exists(state.captureIndexPath)) { ++nextFile; available = true; break; }
  }
  if (!available) return false;
  pcap = SD.open(state.capturePath, FILE_WRITE);
  indexFile = SD.open(state.captureIndexPath, FILE_WRITE);
  if (!pcap || !indexFile) return false;
  // Little-endian PCAP 2.4, microsecond timestamps, LINKTYPE_IEEE802_11, no FCS.
  const uint8_t header[] = {0xd4,0xc3,0xb2,0xa1,2,0,4,0,0,0,0,0,0,0,0,0};
  if (pcap.write(header, sizeof(header)) != sizeof(header) || !write32(pcap, kSnaplen) || !write32(pcap, 105)) return false;
  const char* columns = "packet,uptime_us,clock,utc,epoch_us,gps_fix,fix_age_ms,observer_latitude,observer_longitude,ssid,ssid_hex,ssid_source,bssid,station_mac,transmitter,receiver,channel,rssi_dbm,type,subtype,event,protected,retry,sequence,reason,status,eapol_key_message_hint,key_info,replay_counter,key_data_encrypted,pmkids,malformed,captured_length,original_length,dropped_total,focus_session,focus_scope,focus_bssid,focus_station,focus_match,probe_station,probe_match,observer_mac,ap_est_latitude,ap_est_longitude,ap_location_method,ap_est_rssi_dbm,ap_location_fixes,ap_est_uptime_us,ap_est_utc,ap_est_fix_age_ms,ssid_hidden,ssid_resolved,ssid_reveal_evidence,ap_tsf_us\n";
  if (indexFile.print(columns) != strlen(columns)) return false;
  fileUtc = utc; packetNumber = 0;
  return true;
}
String quoted(const char* text) {
  String out = "\"";
  for (; *text; ++text) { if (*text == '"') out += '"'; out += (*text == '\r' || *text == '\n') ? ' ' : *text; }
  return out + '"';
}
String u64(uint64_t value) { char text[24]; snprintf(text, sizeof(text), "%llu", (unsigned long long)value); return String(text); }
void utcText(uint64_t timestampUs, char text[36]) {
  time_t seconds = timestampUs / 1000000; struct tm tm = {};
  gmtime_r(&seconds, &tm);
  strftime(text, 36, "%Y-%m-%dT%H:%M:%S", &tm);
  const size_t used = strlen(text);
  snprintf(text + used, 36 - used, ".%06luZ", (unsigned long)(timestampUs % 1000000));
}
void writeFrame(AppState& state, const Frame& frame) {
  state.lastRxChannel = frame.channel; state.lastRxMs = uint32_t(frame.uptimeUs / 1000);
  const auto info = WifiFrame::parse(frame.bytes, frame.length);
  char ssid[33] = {}, ssidHex[65] = {};
  const char* ssidSource = "unknown";
  if (info.ssidPresent) { strlcpy(ssid, info.ssid, sizeof(ssid)); strlcpy(ssidHex, info.ssidHex, sizeof(ssidHex)); ssidSource = "frame"; }
  // Probe requests name a requested network, not necessarily the current BSSID.
  const bool attributable = info.bssid[0] && strcasecmp(info.bssid, "FF:FF:FF:FF:FF:FF");
  NetworkName* known = nullptr;
  if (attributable) {
    for (auto& name : names) if (!strcasecmp(name.bssid, info.bssid)) { known = &name; break; }
    if (!known) { known = &names[nextName++ % 64]; *known = NetworkName{}; strlcpy(known->bssid, info.bssid, sizeof(known->bssid)); }
    if (info.type == 0 && (info.subtype == 8 || info.subtype == 5) && info.hiddenSsid) known->hiddenObserved = true;
    if (info.type == 0 && info.ssid[0] && info.subtype != 4) {
      strlcpy(known->name, info.ssid, sizeof(known->name)); strlcpy(known->hex, info.ssidHex, sizeof(known->hex));
      strlcpy(known->ssidEvidence, info.event, sizeof(known->ssidEvidence));
    } else if (!ssid[0] && known->name[0]) {
      strlcpy(ssid, known->name, sizeof(ssid)); strlcpy(ssidHex, known->hex, sizeof(ssidHex)); ssidSource = "beacon_cache";
    }
    // Use AP-transmitted frames, never a client's RSSI, for AP estimates.
    if (frame.hasFix && !strcasecmp(info.transmitter, info.bssid)) {
      if (!known->hasEstimate || known->lastFixId != frame.fixId) { ++known->fixes; known->lastFixId = frame.fixId; }
      if (!known->hasEstimate || frame.rssi > known->estimateRssi) {
        known->hasEstimate = true; known->latitude = frame.latitude; known->longitude = frame.longitude;
        known->estimateRssi = frame.rssi; known->estimateUptimeUs = frame.uptimeUs;
        known->estimateHasUtc = frame.hasUtc; known->estimateUtcUs = frame.timestampUs;
        known->estimateFixAgeMs = frame.fixAgeMs;
      }
    }
    if (state.monitoringActive && known->hasEstimate && !strcasecmp(info.bssid, state.monitorBssid)) {
      state.monitorApEstimateAvailable = true;
      state.monitorApLatitude = known->latitude; state.monitorApLongitude = known->longitude;
      state.monitorApEstimateRssi = known->estimateRssi;
    }
  }
  if (!ssid[0] && attributable) {
    for (uint8_t i = 0; i < state.contactCount; ++i) {
      const auto& contact = state.contacts[i];
      if (contact.protocol == ContactProtocol::Wifi && !strcasecmp(contact.address, info.bssid) && strcasecmp(contact.name, contact.address)) {
        strlcpy(ssid, contact.name, sizeof(ssid)); ssidSource = "scan_cache"; break;
      }
    }
  }
  if (!ssid[0] && state.monitoringActive && !strcasecmp(info.bssid, state.monitorBssid)) {
    strlcpy(ssid, state.monitorSsid, sizeof(ssid)); ssidSource = "selected_target";
  }
  if (state.honorNomap && ssid[0]) {
    const size_t size = strlen(ssid);
    if ((size >= 6 && !strcasecmp(ssid + size - 6, "_nomap")) ||
        (size >= 7 && !strcasecmp(ssid + size - 7, "_optout"))) return;
  }
  if (attributable && info.type == 0 && (info.subtype == 8 || info.subtype == 5) && !strcasecmp(info.transmitter, info.bssid)) {
    WifiSecurity security = WifiSecurity::Unknown;
    for (uint8_t i = 0; i < state.contactCount; ++i)
      if (!state.contacts[i].isClient && state.contacts[i].protocol == ContactProtocol::Wifi && !strcasecmp(state.contacts[i].address, info.bssid)) security = state.contacts[i].security;
    const int at = ContactStore::observe(state, ContactProtocol::Wifi, false, ssid, info.bssid, "", frame.rssi, frame.channel, security);
    if (at >= 0 && known) {
      auto& contact = state.contacts[at];
      if (info.hasApTimer) { contact.apTimerSeen = true; contact.advertisedTsfUs = info.apTimerUs; contact.tsfObservedMs = uint32_t(frame.uptimeUs / 1000); }
      contact.hiddenSsid = contact.hiddenSsid || known->hiddenObserved;
      contact.ssidResolved = contact.hiddenSsid && ssid[0] && strcasecmp(ssid, contact.address);
      if (contact.ssidResolved) strlcpy(contact.ssidEvidence, known->name[0] ? known->ssidEvidence : "scan_result", sizeof(contact.ssidEvidence));
    }
  }
  if (attributable && info.station[0] && !strcasecmp(info.transmitter, info.station)) {
    char name[33]; snprintf(name, sizeof(name), "CLIENT %s", info.station + 9);
    ContactStore::observe(state, ContactProtocol::Wifi, true, name, info.station, info.bssid, frame.rssi, frame.channel, WifiSecurity::Unknown);
  }
  ClientFacts::received(state, info, frame.bytes, frame.length);
  if (attributable && (info.keyMessage || info.pmkidCount)) {
    int apIndex = -1;
    for (uint8_t i = 0; i < state.contactCount; ++i)
      if (state.contacts[i].protocol == ContactProtocol::Wifi && !state.contacts[i].isClient &&
          !strcasecmp(state.contacts[i].address, info.bssid)) { apIndex = i; break; }
    if (apIndex < 0) apIndex = ContactStore::observe(state, ContactProtocol::Wifi, false, ssid, info.bssid, "", frame.rssi, frame.channel, WifiSecurity::Unknown);
    const bool full = completeExchange(info, uint32_t(frame.uptimeUs / 1000));
    if (apIndex >= 0) {
      auto& ap = state.contacts[apIndex];
      if (info.keyMessage) ap.handshakeMask |= uint8_t(1U << (info.keyMessage - 1));
      if (full) ap.fullHandshakeObserved = true;
      if (info.pmkidCount) ap.pmkidObserved = true;
    }
  }
  if (attributable && info.station[0]) {
    int found = -1;
    for (uint8_t i = 0; i < state.labStationCount; ++i)
      if (!strcasecmp(state.labStations[i].bssid, info.bssid) && !strcasecmp(state.labStations[i].address, info.station)) { found = i; break; }
    if (found < 0) {
      if (state.labStationCount < kMaxLabStations) found = state.labStationCount++;
      else {
        found = 0;
        for (uint8_t i = 1; i < kMaxLabStations; ++i)
          if (millis() - state.labStations[i].lastSeenMs > millis() - state.labStations[found].lastSeenMs) found = i;
      }
      strlcpy(state.labStations[found].bssid, info.bssid, sizeof(state.labStations[found].bssid));
      strlcpy(state.labStations[found].address, info.station, sizeof(state.labStations[found].address));
    }
    state.labStations[found].lastSeenMs = millis();
  }
  if ((!pcap || fileUtc != frame.hasUtc) && !openFiles(state, frame.hasUtc)) { fail(state); return; }
  const bool targetAp = state.monitoringActive && state.monitorScope != ReconnectScope::Channel &&
      (!strcasecmp(info.bssid, state.monitorBssid) || !strcasecmp(info.transmitter, state.monitorBssid) || !strcasecmp(info.receiver, state.monitorBssid));
  const bool allClients = !strcasecmp(state.monitorStation, "FF:FF:FF:FF:FF:FF");
  const bool targetClient = state.monitoringActive && !allClients &&
      (!strcasecmp(info.station, state.monitorStation) || !strcasecmp(info.transmitter, state.monitorStation) || !strcasecmp(info.receiver, state.monitorStation));
  const bool apBeacon = info.type == 0 && info.subtype == 8 && targetAp;
  const bool focusMatch = state.monitoringActive && (state.monitorScope == ReconnectScope::Channel ? frame.channel == state.captureChannel :
      ((targetAp && (allClients || targetClient || apBeacon)) || (info.type == 1 && targetClient)));
  const bool probeMatch = state.pmkidProbeActive && targetAp &&
      (!strcasecmp(info.station, state.pmkidProbeStation) || !strcasecmp(info.transmitter, state.pmkidProbeStation) || !strcasecmp(info.receiver, state.pmkidProbeStation));
  bool ok = write32(pcap, frame.timestampUs / 1000000) && write32(pcap, frame.timestampUs % 1000000) &&
      write32(pcap, frame.length) && write32(pcap, frame.originalLength) &&
      pcap.write(frame.bytes, frame.length) == frame.length;
  char utc[36] = {};
  if (frame.hasUtc) utcText(frame.timestampUs, utc);
  String row; row.reserve(1024);
  row += String(++packetNumber) + ',' + u64(frame.uptimeUs) + ',' + (frame.hasUtc ? "gps_utc," : "uptime,") + utc + ',';
  if (frame.hasUtc) row += u64(frame.timestampUs);
  row += ','; row += frame.hasFix ? "1," : "0,"; row += String(frame.fixAgeMs); row += ',';
  if (frame.hasFix) row += String(frame.latitude, 7) + ',' + String(frame.longitude, 7);
  else row += ',';
  row += ','; row += quoted(ssid); row += ','; row += ssidHex; row += ','; row += ssidSource;
  row += ','; row += info.bssid; row += ','; row += info.station; row += ','; row += info.transmitter; row += ','; row += info.receiver;
  row += ','; row += String(frame.channel) + ',' + String(frame.rssi) + ',' + String(info.type) + ',' + String(info.subtype) + ',' + info.event;
  row += info.protectedFrame ? ",1" : ",0"; row += info.retry ? ",1," : ",0,"; row += String(info.sequence); row += ',';
  if (info.hasReason) row += String(info.reason);
  row += ','; if (info.hasStatus) row += String(info.status);
  row += ','; if (info.keyMessage) row += String(info.keyMessage);
  row += ','; if (info.eapolKey) row += String(info.keyInfo);
  row += ','; row += info.replayCounter;
  row += info.keyDataEncrypted ? ",1," : ",0,"; row += info.pmkids;
  row += info.malformed ? ",1," : ",0,";
  row += String(frame.length) + ',' + String(frame.originalLength) + ',' + String(dropped.load(std::memory_order_relaxed)) + ',';
  if (state.monitoringActive) row += String(state.monitorSession);
  row += ','; if (state.monitoringActive) row += state.monitorScope == ReconnectScope::Channel ? "channel" : state.monitorScope == ReconnectScope::Ap ? "ap" : "client";
  row += ','; if (state.monitoringActive) row += state.monitorBssid;
  row += ','; if (state.monitoringActive) row += state.monitorStation;
  row += focusMatch ? ",1," : ",0,";
  if (state.pmkidProbeActive) row += state.pmkidProbeStation;
  row += probeMatch ? ",1," : ",0,";
  row += state.observerMac; row += ',';
  if (known && known->hasEstimate) {
    row += String(known->latitude, 7) + ',' + String(known->longitude, 7) + ",strongest_signal_observer_fix," + String(known->estimateRssi) + ',' + String(known->fixes) + ',' + u64(known->estimateUptimeUs) + ',';
    char estimateUtc[36] = {};
    if (known->estimateHasUtc) utcText(known->estimateUtcUs, estimateUtc);
    row += estimateUtc; row += ','; row += String(known->estimateFixAgeMs);
  } else row += ",,,,,,,";
  row += ','; row += known && known->hiddenObserved ? "1," : "0,";
  row += known && known->hiddenObserved && ssid[0] ? "1," : "0,";
  if (known && known->hiddenObserved && ssid[0]) row += known->name[0] ? known->ssidEvidence : "scan_result";
  row += ','; if (info.hasApTimer) row += u64(info.apTimerUs);
  row += '\n';
  ok = indexFile.print(row) == row.length() && ok;
  if (!ok) { fail(state); return; }
  TattleTale::received(state, info, uint32_t(frame.uptimeUs / 1000), utc, state.capturePath, packetNumber, frame.hasFix, frame.latitude, frame.longitude);
  ++state.capturedFrames;
  if (frame.length != frame.originalLength) ++state.captureTruncated;
  if (info.eapol) ++state.captureEapol;
  state.capturePmkids += info.pmkidCount;
  if (probeMatch) state.pmkidProbeFinds += info.pmkidCount;
  if (focusMatch) {
    ++state.monitorFrames;
    if (info.eapol) ++state.monitorEapol;
    state.monitorPmkids += info.pmkidCount;
    if (info.keyMessage >= 1 && info.keyMessage <= 4) ++state.monitorKeyFrames[info.keyMessage - 1];
  }
}
void drain(AppState& state, unsigned limit) {
  while (limit-- && !state.captureWriteFailed) {
    const unsigned read = tail.load(std::memory_order_relaxed);
    if (read == head.load(std::memory_order_acquire)) break;
    writeFrame(state, queue[read]);
    tail.store((read + 1) % queueSlots, std::memory_order_release);
  }
  state.captureDropped = dropped.load(std::memory_order_relaxed);
}
}  // namespace

void publishGps(const GpsState& gps) {
  Anchor next;
  next.sampledUs = esp_timer_get_time();
  const uint32_t now = millis();
  next.fixAgeMs = now - gps.lastFixMs; next.utcAgeMs = now - gps.utcUpdatedMs;
  next.fixId = gps.lastFixMs;
  next.hasFix = gps.hasFix && gps.receiverDetected;
  next.hasUtc = gps.utcValid;
  next.utcUs = uint64_t(gps.utcEpochSeconds) * 1000000 + uint64_t(gps.utcFractionMs) * 1000 + uint64_t(next.utcAgeMs) * 1000;
  next.latitude = gps.latitude; next.longitude = gps.longitude;
  portENTER_CRITICAL(&anchorMux); anchor = next; portEXIT_CRITICAL(&anchorMux);
}
void stop(AppState& state) {
  accepting.store(false, std::memory_order_release);
  if (state.captureActive) esp_wifi_set_promiscuous(false);
  state.captureActive = false;
  if (queue) drain(state, queueSlots);
  closeFiles();
}
void retryStorage(AppState& state) {
  stop(state);
  const unsigned read = tail.load(std::memory_order_relaxed), write = head.load(std::memory_order_acquire);
  if (queueSlots) dropped.fetch_add((write + queueSlots - read) % queueSlots, std::memory_order_relaxed);
  tail.store(write, std::memory_order_release);
  state.captureWriteFailed = false;
}
void poll(AppState& state) {
  const bool wanted = state.scanningEnabled && state.labAcknowledged && state.wifiReady && state.sdAvailable && !state.logWriteFailed && !state.captureWriteFailed;
  if (!wanted) { if (state.captureActive) stop(state); return; }
  if (!state.captureActive) {
    if (!queue) {
      queueSlots = 64;
      queue = static_cast<Frame*>(heap_caps_malloc(queueSlots * sizeof(Frame), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
      if (!queue) {
        queueSlots = 4;
        queue = static_cast<Frame*>(heap_caps_malloc(queueSlots * sizeof(Frame), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
      }
      if (!queue) { queueSlots = 0; state.captureWriteFailed = true; return; }
    }
    // Confirm that capture files can be created before enabling a test burst.
    const bool utc = state.gps.utcValid && millis() - state.gps.utcUpdatedMs <= kFreshMs;
    if (!openFiles(state, utc)) { fail(state); return; }
    wifi_promiscuous_filter_t filter = {};
    filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_CTRL | WIFI_PROMIS_FILTER_MASK_DATA;
    wifi_promiscuous_filter_t controls = {}; controls.filter_mask = WIFI_PROMIS_CTRL_FILTER_MASK_ALL;
    state.captureReady = esp_wifi_set_promiscuous_rx_cb(receive) == ESP_OK &&
        esp_wifi_set_promiscuous_filter(&filter) == ESP_OK &&
        esp_wifi_set_promiscuous_ctrl_filter(&controls) == ESP_OK && esp_wifi_set_promiscuous(true) == ESP_OK;
    if (!state.captureReady) { fail(state); return; }
    state.captureActive = true;
    accepting.store(true, std::memory_order_release);
  }
  drain(state, 4);
  if (millis() - lastFlushMs >= 1000) {
    lastFlushMs = millis();
    if (pcap) pcap.flush();
    if (indexFile) indexFile.flush();
    if ((pcap && pcap.getWriteError()) || (indexFile && indexFile.getWriteError())) fail(state);
  }
}
}  // namespace PacketCapture
