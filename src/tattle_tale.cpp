#include "tattle_tale.h"
#include "packet_capture.h"
#include <Arduino.h>
#include <SD.h>
#include <string.h>
#include <strings.h>

namespace TattleTale {
namespace {
File logFile;
bool priorScanning = false, priorMonitoring = false;
uint8_t priorChannel = 0;
String quoted(const char* value) {
  String out = "\"";
  for (; *value; ++value) { if (*value == '"') out += '"'; out += *value == '\r' || *value == '\n' ? ' ' : *value; }
  return out + '"';
}
bool event(AppState& state, const char* name, const char* client, const char* detail,
           const char* frame = "", const char* capture = "", uint32_t packet = 0,
           const char* utc = "", bool fix = false, double lat = 0, double lon = 0) {
  String row = String(millis()) + ',' + utc + ',' + state.tattle.bssid + ',' + client + ',' + name + ',' + quoted(detail) + ',' + frame + ',' + capture + ',';
  if (packet) row += String(packet);
  row += ','; row += state.observerMac; row += ',';
  if (fix) row += String(lat, 7) + ',' + String(lon, 7); else row += ',';
  row += '\n';
  const bool ok = logFile && logFile.print(row) == row.length();
  if (logFile) logFile.flush();
  return ok && !logFile.getWriteError();
}
void finish(AppState& state, const char* outcome, bool cancelled = false, bool failed = false) {
  auto& run = state.tattle;
  if (!run.active) return;
  strlcpy(run.outcome, outcome, sizeof(run.outcome));
  if (!event(state, failed ? "error" : cancelled ? "cancelled" : "completed", run.client, outcome)) failed = true;
  if (logFile) { logFile.flush(); logFile.close(); }
  run.active = false; run.completed = !cancelled && !failed; run.cancelled = cancelled; run.failed = failed;
  state.scanningEnabled = priorScanning; state.captureChannel = priorChannel; state.monitoringActive = priorMonitoring;
}
}  // namespace

bool start(AppState& state, const char* bssid, const char* client, uint32_t seconds, bool reconnectWatch) {
  if (state.tattle.active || state.reconnectActive || state.captureChannel || !state.wifiReady || !state.sdAvailable || state.captureWriteFailed || !state.labAcknowledged || state.historyLoading || state.webProvisioning) return false;
  const ContactObservation* target = nullptr;
  for (uint8_t i = 0; i < state.contactCount; ++i)
    if (!state.contacts[i].isClient && state.contacts[i].protocol == ContactProtocol::Wifi && !strcasecmp(state.contacts[i].address, bssid)) { target = &state.contacts[i]; break; }
  if (!target || !target->channel || seconds < 30 || seconds > 300) return false;
  if (client && client[0]) {
    bool found = false;
    for (uint8_t i = 0; i < state.contactCount; ++i) if (state.contacts[i].isClient && !strcasecmp(state.contacts[i].address, client) && !strcasecmp(state.contacts[i].parentBssid, bssid)) found = true;
    if (!found) return false;
  }
  if (logFile) logFile.close();
  char path[40] = {};
  for (unsigned number = 1; number < 100000; ++number) {
    snprintf(path, sizeof(path), "/tattle-%05u.csv", number);
    if (!SD.exists(path)) break;
    path[0] = 0;
  }
  if (!path[0]) return false;
  logFile = SD.open(path, FILE_WRITE);
  if (!logFile || !logFile.println("uptime_ms,utc,ap_bssid,client_mac,event,detail,frame_type,capture_file,packet,observer_mac,observer_latitude,observer_longitude")) { if (logFile) logFile.close(); return false; }
  TattleState run;
  run.active = true; run.startedMs = millis(); run.durationMs = seconds * 1000;
  run.channel = target->channel; run.wasHidden = target->hiddenSsid; run.reconnectWatch = reconnectWatch;
  strlcpy(run.bssid, bssid, sizeof(run.bssid)); strlcpy(run.client, client ? client : "", sizeof(run.client));
  strlcpy(run.ssid, target->name, sizeof(run.ssid)); strlcpy(run.logPath, path, sizeof(run.logPath));
  strlcpy(run.outcome, "Observing received frames on the selected channel", sizeof(run.outcome));
  priorScanning = state.scanningEnabled; priorChannel = state.captureChannel; priorMonitoring = state.monitoringActive;
  state.tattle = run; state.scanningEnabled = true; state.captureChannel = 0; state.monitoringActive = false;
  if (!event(state, "started", run.client, reconnectWatch ? "passive_reconnection_watch" : "passive_ssid_watch")) { finish(state, "Evidence log could not be written", false, true); return false; }
  return true;
}
void cancel(AppState& state, const char* reason) { finish(state, reason, true); }
void poll(AppState& state) {
  const auto& run = state.tattle;
  if (!run.active) return;
  if (!state.sdAvailable || state.captureWriteFailed || state.logWriteFailed) { finish(state, "Stopped: capture or SD error", false, true); return; }
  if (millis() - run.startedMs < run.durationMs) return;
  PacketCapture::stop(state); // drain queued evidence before closing the window
  if (state.captureWriteFailed) { finish(state, "Stopped: queued capture could not be saved", false, true); return; }
  finish(state, run.evidenceCount ? "Completed: SSID observed; review packet evidence and client outcomes" : "Completed: no SSID observed; missing observations are not proof of failure");
}
void received(AppState& state, const WifiFrame::Info& info, uint32_t uptimeMs, const char* utc,
              const char* capture, uint32_t packet, bool hasLocation, double latitude, double longitude) {
  auto& run = state.tattle;
  if (!run.active || int32_t(uptimeMs - run.startedMs) < 0 || uint32_t(uptimeMs - run.startedMs) > run.durationMs || strcasecmp(info.bssid, run.bssid)) return;
  ++run.frames;
  if (info.hasApTimer && !strcasecmp(info.transmitter, run.bssid)) {
    if (run.timerSeen && info.apTimerUs < run.lastApTimerUs) {
      run.timerResetObserved = true;
      if (!event(state, "tsf_decrease_observed", "", "Advertised timer moved backward; not proof of reboot", info.event, capture, packet, utc, hasLocation, latitude, longitude)) { finish(state, "Stopped: timer event could not be saved", false, true); return; }
    }
    run.timerSeen = true; run.lastApTimerUs = info.apTimerUs;
  }
  if (info.type == 0 && info.subtype == 8) {
    const uint32_t gap = run.lastBeaconMs ? uptimeMs - run.lastBeaconMs : uptimeMs - run.startedMs;
    if (gap > run.longestGapMs) run.longestGapMs = gap;
    if (gap >= 3000) run.apReturned = true;
    run.lastBeaconMs = uptimeMs; ++run.beacons;
    if (info.hiddenSsid) run.wasHidden = true;
  }
  // Only actual management-frame SSID bytes count as a name disclosure.
  if (info.type == 0 && info.ssidPresent && !info.hiddenSsid && info.ssid[0] && !info.malformed &&
      (info.subtype == 0 || info.subtype == 2 || info.subtype == 5 || info.subtype == 8)) {
    bool duplicate = false;
    for (uint8_t i = 0; i < run.evidenceCount; ++i)
      if (!strcmp(run.evidence[i].ssidHex, info.ssidHex) && !strcmp(run.evidence[i].frameType, info.event)) duplicate = true;
    if (!duplicate && run.evidenceCount < 8) {
      auto& evidence = run.evidence[run.evidenceCount++];
      strlcpy(evidence.ssid, info.ssid, sizeof(evidence.ssid)); strlcpy(evidence.ssidHex, info.ssidHex, sizeof(evidence.ssidHex));
      strlcpy(evidence.frameType, info.event, sizeof(evidence.frameType)); strlcpy(evidence.capture, capture, sizeof(evidence.capture));
      strlcpy(evidence.utc, utc, sizeof(evidence.utc)); evidence.packet = packet; evidence.uptimeMs = uptimeMs;
      evidence.hasLocation = hasLocation; evidence.latitude = latitude; evidence.longitude = longitude;
      strlcpy(run.ssid, info.ssid, sizeof(run.ssid));
      if (!event(state, "ssid_observed", info.station, info.ssid, info.event, capture, packet, utc, hasLocation, latitude, longitude)) finish(state, "Stopped: evidence log write failed", false, true);
    }
  }
  if (!run.active || (run.client[0] && strcasecmp(info.station, run.client))) return;
  if (info.eapol) ++run.eapol;
  if (!info.station[0]) return;
  ReconnectObservation* client = nullptr;
  for (uint8_t i = 0; i < run.clientCount; ++i) if (!strcasecmp(run.clients[i].address, info.station)) client = &run.clients[i];
  if (!client && run.clientCount < 24) { client = &run.clients[run.clientCount++]; strlcpy(client->address, info.station, sizeof(client->address)); }
  if (!client) return;
  if (info.type == 0 && (info.subtype == 0 || info.subtype == 2)) ++client->requests;
  if (info.type == 0 && (info.subtype == 1 || info.subtype == 3) && info.hasStatus) {
    ++client->responses; client->lastStatus = info.status; if (info.status) ++client->rejects;
    if (!event(state, info.status ? "association_rejected" : "association_success_observed", info.station, "Observed management response; not an application reachability test", info.event, capture, packet, utc, hasLocation, latitude, longitude)) { finish(state, "Stopped: association event could not be saved", false, true); return; }
  }
  if (info.type == 2 && !strcasecmp(info.transmitter, info.station)) ++client->traffic;
  if (info.eapol) ++client->eapol;
}
}  // namespace TattleTale
