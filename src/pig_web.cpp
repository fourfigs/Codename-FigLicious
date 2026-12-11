#include "pig_web.h"
#include "version.h"
#include "pig_web_asset.h"
#include "sighting_history.h"
#include "packet_capture.h"
#include "client_facts.h"
#include "tattle_tale.h"
#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include "network_marks.h"
#include <SD.h>
#include <esp_wifi.h>
#include <stdlib.h>
#include <ctype.h>

namespace PigWeb {
namespace {
WebServer server(80);
AppState* state = nullptr;
void (*dispatch)(UiAction) = nullptr;
String ssid, password, host;
bool joining = false, pendingSwitch = false, resumeScan = false;
uint32_t joinSince = 0, switchAt = 0, lastStatus = 0;
constexpr char kSetupSsid[] = "Figlicious";
constexpr char kSetupPassword[] = "FigNewtons-Setup";
constexpr char kDashboardUser[] = "FIG";
constexpr char kDashboardPassword[] = "Newtons";

String quote(const char* value) {
  String out = "\"";
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(value); *p; ++p) {
    if (*p == '"' || *p == '\\') { out += '\\'; out += char(*p); }
    else if (*p < 32 || *p > 126) { char escape[7]; snprintf(escape, sizeof(escape), "\\u%04x", *p); out += escape; }
    else out += char(*p);
  }
  return out + '"';
}
const char* kind(DeviceKind type) { return type == DeviceKind::Ble ? "ble" : type == DeviceKind::WifiClient ? "client" : "ap"; }
void headers() {
  server.sendHeader("Cache-Control", "no-store"); server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("Referrer-Policy", "no-referrer");
}
bool auth(bool mutation = false) {
  headers();
  if (!server.authenticate(kDashboardUser, kDashboardPassword)) { server.requestAuthentication(BASIC_AUTH, "FIGlicious local dashboard"); return false; }
  if (mutation && server.header("X-PIGlicious-Request") != "local") { server.send(403, "text/plain", "A local dashboard request is required"); return false; }
  if (mutation && server.hasHeader("Origin") && server.header("Origin") != "http://" + server.hostHeader()) { server.send(403, "text/plain", "Origin mismatch"); return false; }
  return true;
}
#if defined(FIGLICIOUS_LITTLE_PIG)
void recordDashboardVisit() {
  struct Visitor { uint32_t address = 0, lastVisit = 0; bool used = false; };
  static Visitor visitors[4];
  const uint32_t address = static_cast<uint32_t>(server.client().remoteIP());
  const uint32_t now = millis();
  Visitor* oldest = &visitors[0];
  for (auto& visitor : visitors) {
    if (visitor.used && visitor.address == address) {
      if (now - visitor.lastVisit >= 60000) ++state->webVisitEvents;
      visitor.lastVisit = now;
      return;
    }
    if (!visitor.used) { oldest = &visitor; break; }
    if (now - visitor.lastVisit > now - oldest->lastVisit) oldest = &visitor;
  }
  *oldest = {address, now, true};
  ++state->webVisitEvents;
}
#endif
String phase() {
  if (state->webProvisioning) return "WEB SETUP";
  if (joining) return "JOINING WIFI";
  if (state->historyLoading) return "RESTORING HISTORY";
  if (state->tattle.active) return "TATTLE TALE WATCH";
  if (state->pmkidProbeActive) return "PMKID CHECK";
  if (state->reconnectActive) return "RECONNECT TEST";
  if (!state->scanningEnabled) return "PAUSED";
  if (state->wifiScanInProgress) return "WIFI SCAN";
  if (state->bleScanInProgress) return "BLE SCAN";
  return state->captureChannel ? "TARGET MONITOR" : "BETWEEN SCANS";
}
String location(bool valid, double lat, double lon) {
  return valid ? String("{\"lat\":") + String(lat, 7) + ",\"lon\":" + String(lon, 7) + '}' : String("null");
}
String number64(uint64_t value) { char text[24]; snprintf(text, sizeof(text), "%llu", (unsigned long long)value); return String(text); }
String device(const ContactObservation& entry) {
  String out = "{\"name\":" + quote(entry.name) + ",\"address\":" + quote(entry.address) + ",\"parent\":" + quote(entry.parentBssid);
  out += ",\"kind\":" + quote(kind(SightingHistory::kindOf(entry))) + ",\"rssi\":" + String(entry.rssiDbm) + ",\"channel\":" + String(entry.channel);
  out += ",\"hidden\":" + String(entry.hiddenSsid ? "true" : "false") + ",\"resolved\":" + (entry.ssidResolved ? "true" : "false") + ",\"ssidEvidence\":" + quote(entry.ssidEvidence);
  out += ",\"deviceName\":" + quote(entry.deviceName) + ",\"ip\":" + quote(entry.ipAddress) + ",\"nameSource\":" + quote(entry.nameSource) + ",\"ipSource\":" + quote(entry.ipSource);
  out += ",\"apTimerSeconds\":" + (entry.apTimerSeen ? number64(entry.advertisedTsfUs / 1000000) : String("null"));
  out += ",\"apTimerAgeMs\":" + (entry.apTimerSeen ? String(uint32_t(millis() - entry.tsfObservedMs)) : String("null"));
  out += ",\"ageMs\":" + String(uint32_t(millis() - entry.lastSeenMs)) + ",\"encounters\":" + String(entry.encounters) + ",\"sessions\":" + String(entry.sessions) + ",\"locations\":" + String(entry.locations);
  out += ",\"trusted\":" + String(entry.trusted ? "true" : "false") + ",\"review\":" + (entry.review ? "true" : "false");
  out += ",\"starred\":" + String(entry.starred ? "true" : "false") + ",\"ouiWatched\":" + (entry.ouiWatched ? "true" : "false");
  out += ",\"handshakeMask\":" + String(entry.handshakeMask) + ",\"fullHandshake\":" + (entry.fullHandshakeObserved ? "true" : "false") + ",\"pmkid\":" + (entry.pmkidObserved ? "true" : "false");
  out += ",\"location\":" + location(entry.hasLocation, entry.latitude, entry.longitude) + '}'; return out;
}
String savedDevice(const SightingRecord& record) {
  String out = "{\"name\":" + quote(record.name) + ",\"address\":" + quote(record.address) + ",\"parent\":" + quote(record.parentBssid) + ",\"kind\":" + quote(kind(record.kind));
  out += ",\"rssi\":" + String(record.lastRssi) + ",\"channel\":" + String(record.channel) + ",\"firstEpoch\":" + String(record.firstEpoch) + ",\"lastEpoch\":" + String(record.lastEpoch);
  out += ",\"encounters\":" + String(record.encounters) + ",\"sessions\":" + String(record.sessions) + ",\"locations\":" + String(record.locations);
  out += ",\"trusted\":" + String(record.trusted ? "true" : "false") + ",\"review\":" + (SightingHistory::needsReview(record) ? "true" : "false");
  out += ",\"location\":" + location(record.hasLocation, record.latitude, record.longitude) + '}'; return out;
}
void startJson() { server.setContentLength(CONTENT_LENGTH_UNKNOWN); server.send(200, "application/json", ""); }
void sendTattle() {
  const auto& run = state->tattle;
  String out = "{\"active\":" + String(run.active ? "true" : "false") + ",\"completed\":" + (run.completed ? "true" : "false") + ",\"cancelled\":" + (run.cancelled ? "true" : "false") + ",\"failed\":" + (run.failed ? "true" : "false");
  out += ",\"bssid\":" + quote(run.bssid) + ",\"client\":" + quote(run.client) + ",\"ssid\":" + quote(run.ssid) + ",\"wasHidden\":" + (run.wasHidden ? "true" : "false");
  const uint32_t elapsed = millis() - run.startedMs;
  out += ",\"remaining\":" + String(run.active && elapsed < run.durationMs ? (run.durationMs - elapsed + 999) / 1000 : 0) + ",\"channel\":" + String(run.channel);
  out += ",\"outcome\":" + quote(run.outcome) + ",\"log\":" + quote(run.logPath) + ",\"frames\":" + String(run.frames) + ",\"beacons\":" + String(run.beacons) + ",\"eapol\":" + String(run.eapol);
  out += ",\"apReturned\":" + String(run.apReturned ? "true" : "false") + ",\"longestGapMs\":" + String(run.longestGapMs);
  out += ",\"timerWentBack\":" + String(run.timerResetObserved ? "true" : "false") + ",\"apTimerSeconds\":" + (run.timerSeen ? number64(run.lastApTimerUs / 1000000) : String("null")) + ",\"evidence\":[";
  server.sendContent(out);
  for (uint8_t i = 0; i < run.evidenceCount; ++i) {
    const auto& evidence = run.evidence[i];
    out = i ? "," : "";
    out += "{\"ssid\":" + quote(evidence.ssid) + ",\"ssidHex\":" + quote(evidence.ssidHex) + ",\"frame\":" + quote(evidence.frameType) + ",\"capture\":" + quote(evidence.capture);
    out += ",\"packet\":" + String(evidence.packet) + ",\"uptimeMs\":" + String(evidence.uptimeMs) + ",\"utc\":" + quote(evidence.utc) + ",\"location\":" + location(evidence.hasLocation, evidence.latitude, evidence.longitude) + '}';
    server.sendContent(out);
  }
  server.sendContent("],\"clients\":[");
  for (uint8_t i = 0; i < run.clientCount; ++i) {
    const auto& client = run.clients[i]; out = i ? "," : "";
    out += "{\"mac\":" + quote(client.address) + ",\"requests\":" + String(client.requests) + ",\"responses\":" + String(client.responses) + ",\"status\":" + String(client.lastStatus) + ",\"rejects\":" + String(client.rejects) + ",\"traffic\":" + String(client.traffic) + ",\"eapol\":" + String(client.eapol) + '}';
    server.sendContent(out);
  }
  server.sendContent("]}");
}
void snapshot() {
  if (!auth()) return;
  startJson();
  String out = "{\"phase\":" + quote(phase().c_str()) + ",\"scanning\":" + String(state->scanningEnabled ? "true" : "false") + ",\"channel\":" + String(state->lastRxChannel);
  out += ",\"version\":" + quote(PIG_VERSION);
  out += ",\"headless\":" + String(state->headless ? "true" : "false") + ",\"labAcknowledged\":" + (state->labAcknowledged ? "true" : "false");
  out += ",\"uptimeMs\":" + String(millis()) + ",\"channelAgeMs\":" + String(uint32_t(millis() - state->lastRxMs)) + ",\"observer\":" + quote(state->observerMac);
  out += ",\"frames\":" + String(state->capturedFrames) + ",\"drops\":" + String(state->captureDropped) + ",\"eapol\":" + String(state->captureEapol) + ",\"pmkids\":" + String(state->capturePmkids);
  out += ",\"known\":" + String(state->knownDevices) + ",\"repeat\":" + String(state->repeatDevices) + ",\"review\":" + String(state->reviewDevices);
  out += ",\"watchedOuis\":" + quote(state->watchedOuis);
  out += ",\"historyLoading\":" + String(state->historyLoading ? "true" : "false") + ",\"historyError\":" + (state->historyWriteFailed ? "true" : "false") + ",\"historyFull\":" + (state->historyFull ? "true" : "false") + ",\"captureError\":" + (state->captureWriteFailed ? "true" : "false");
  out += ",\"gps\":{\"fix\":" + String(state->gps.hasFix ? "true" : "false") + ",\"lat\":" + String(state->gps.latitude, 7) + ",\"lon\":" + String(state->gps.longitude, 7) + '}';
  out += ",\"pig\":{\"mood\":" + quote(state->pigMood) + ",\"message\":" + quote(state->pigMessage) + ",\"level\":" + String(state->pigLevel) + '}';
  out += ",\"web\":{\"status\":" + quote(state->webStatus) + ",\"ssid\":" + quote(state->webSsid) + ",\"host\":" + quote(host.c_str()) + "},\"contacts\":[";
  server.sendContent(out); out = "";
  for (uint8_t i = 0; i < state->contactCount; ++i) {
    if (i) out += ','; out += device(state->contacts[i]);
    if (out.length() >= 1200) { server.sendContent(out); out = ""; }
  }
  out += "],\"tattle\":"; server.sendContent(out); sendTattle(); server.sendContent("}"); server.sendContent("");
}
void history() {
  if (!auth()) return;
  if (!state->historyReady) { server.send(503, "text/plain", state->historyLoading ? "Local history is still loading" : "Insert an SD card to retain sighting history"); return; }
  uint32_t cursor = strtoul(server.arg("cursor").c_str(), nullptr, 10); if (cursor > 4096) { server.send(400, "text/plain", "Invalid cursor"); return; }
  startJson(); server.sendContent("{\"records\":[");
  SightingRecord record; unsigned count = 0;
  while (count < 32 && SightingHistory::next(cursor, record)) { server.sendContent((count ? String(",") : String()) + savedDevice(record)); ++count; }
  server.sendContent(String("],\"next\":") + String(count == 32 ? cursor : 0) + '}'); server.sendContent("");
}
bool validMac(const String& mac) {
  if (mac.length() != 17) return false;
  for (unsigned i = 0; i < 17; ++i) if (i % 3 == 2 ? mac[i] != ':' : !isxdigit(mac[i])) return false;
  return true;
}
void tattleStart() {
  if (!auth(true)) return;
  const String bssid = server.arg("bssid"), client = server.arg("client"), method = server.arg("method");
  if (!validMac(bssid) || (!client.isEmpty() && !validMac(client)) || (method != "packets" && method != "extended" && method != "reboot" && method != "reconnect")) { server.send(400, "text/plain", "Invalid passive observation target or method"); return; }
  const uint32_t seconds = method == "reboot" ? 300 : method == "packets" ? 60 : 180;
  if (!TattleTale::start(*state, bssid.c_str(), client.c_str(), seconds, method == "reboot" || method == "reconnect")) { server.send(409, "text/plain", "Resume channel discovery, finish the current watch, and check SD/capture readiness. Select an AP/client in the live cache."); return; }
  server.send(200, "application/json", "{\"ok\":true}");
}
void tattleCancel() {
  if (!auth(true)) return;
  TattleTale::cancel(*state, "Stopped by operator"); server.send(200, "application/json", "{\"ok\":true}");
}
void clients() {
  if (!auth()) return;
  const String bssid = server.arg("bssid");
  if (!validMac(bssid) || !state->sdAvailable) { server.send(400, "text/plain", "A valid AP BSSID and mounted SD card are required"); return; }
  uint32_t cursor = strtoul(server.arg("cursor").c_str(), nullptr, 10);
  if (cursor > 100000) { server.send(400, "text/plain", "Invalid cursor"); return; }
  startJson(); server.sendContent("{\"clients\":[");
  ClientFacts::Record record; unsigned count = 0;
  while (count < 24 && ClientFacts::next(bssid.c_str(), cursor, record)) {
    String out = count ? "," : "";
    out += "{\"mac\":" + quote(record.mac) + ",\"deviceName\":" + quote(record.name) + ",\"ip\":" + quote(record.ip) + ",\"nameSource\":" + quote(record.nameSource) + ",\"ipSource\":" + quote(record.ipSource) + ",\"observedEpoch\":" + String(record.observedEpoch) + '}';
    server.sendContent(out); ++count;
  }
  server.sendContent(String("],\"next\":") + String(count == 24 ? cursor : 0) + '}'); server.sendContent("");
}
void trust() {
  if (!auth(true)) return;
  const String type = server.arg("kind"), address = server.arg("address"), value = server.arg("trusted");
  if (!validMac(address) || (type != "ap" && type != "client" && type != "ble") || (value != "0" && value != "1")) { server.send(400, "text/plain", "Invalid device identity"); return; }
  const auto kind = type == "ble" ? DeviceKind::Ble : type == "client" ? DeviceKind::WifiClient : DeviceKind::WifiAp;
  if (!SightingHistory::setTrusted(*state, kind, address.c_str(), value == "1")) { server.send(409, "text/plain", "Could not persist trusted status; check SD history"); return; }
  server.send(200, "application/json", "{\"ok\":true}");
}
void favorite() {
  if (!auth(true)) return;
  const String address = server.arg("address"), value = server.arg("starred");
  char key[14];
  if (!validMac(address) || !favoriteKey(address.c_str(), key) || (value != "0" && value != "1")) {
    server.send(400, "text/plain", "Invalid AP identity or favorite state"); return;
  }
  Preferences marks;
  if (!marks.begin("fig-marks", false) || marks.putBool(key, value == "1") != 1) {
    marks.end(); server.send(500, "text/plain", "Could not save favorite"); return;
  }
  marks.end();
  for (uint8_t i = 0; i < state->contactCount; ++i)
    if (state->contacts[i].protocol == ContactProtocol::Wifi && !state->contacts[i].isClient &&
        !strcasecmp(state->contacts[i].address, address.c_str())) state->contacts[i].starred = value == "1";
  server.send(200, "application/json", "{\"ok\":true}");
}
void watchlist() {
  if (!auth(true)) return;
  const String input = server.arg("ouis");
  if (input.length() > 160) { server.send(400, "text/plain", "OUI list is too long"); return; }
  String normalized, token;
  auto appendToken = [&]() -> bool {
    if (!token.length()) return true;
    if (token.length() != 6 || normalized.length() + token.length() + 1 >= sizeof(state->watchedOuis)) return false;
    if (normalized.length()) normalized += ',';
    normalized += token; token = ""; return true;
  };
  for (unsigned i = 0; i <= input.length(); ++i) {
    const char c = i == input.length() ? ',' : input[i];
    if (c == ':' || c == '-') continue;
    if (c == ',' || isspace(static_cast<unsigned char>(c))) {
      if (!appendToken()) { server.send(400, "text/plain", "Use six hex digits per OUI"); return; }
    } else if (isxdigit(static_cast<unsigned char>(c)) && token.length() < 6) token += char(toupper(c));
    else { server.send(400, "text/plain", "Use six hex digits per OUI"); return; }
  }
  Preferences marks;
  if (!marks.begin("fig-marks", false)) {
    server.send(500, "text/plain", "Could not open OUI list storage"); return;
  }
  const bool saved = normalized.length() ? marks.putString("ouis", normalized) == normalized.length() :
                                         (!marks.isKey("ouis") || marks.remove("ouis"));
  if (!saved) {
    marks.end(); server.send(500, "text/plain", "Could not save OUI list"); return;
  }
  marks.end();
  strlcpy(state->watchedOuis, normalized.c_str(), sizeof(state->watchedOuis));
  for (uint8_t i = 0; i < state->contactCount; ++i)
    state->contacts[i].ouiWatched = state->contacts[i].protocol == ContactProtocol::Wifi && !state->contacts[i].isClient &&
        watchedOui(state->contacts[i].address, state->watchedOuis);
  server.send(200, "application/json", "{\"ok\":true}");
}
void scan() {
  if (!auth(true)) return;
  if (!state->labAcknowledged || state->webProvisioning || joining) { server.send(409, "text/plain", "Confirm lab use and finish Wi-Fi setup first"); return; }
  const String value = server.arg("enabled");
  if (value != "0" && value != "1") { server.send(400, "text/plain", "Invalid scan state"); return; }
  if (state->scanningEnabled != (value == "1") && dispatch) dispatch(UiAction::ToggleScanning);
  server.send(200, "application/json", "{\"ok\":true}");
}
void confirmLab() {
  if (!auth(true)) return;
  if (server.arg("confirmed") != "1" || !dispatch) { server.send(400, "text/plain", "Check the lab-use confirmation first"); return; }
  // Repeated confirmations are idempotent.
  state->labCheckboxChecked = true;
  dispatch(UiAction::ConfirmLabUse);
  server.send(200, "application/json", "{\"ok\":true}");
}
void configure() {
  if (!auth(true)) return;
  const String nextSsid = server.arg("ssid"), nextPassword = server.arg("password");
  bool validPassword = nextPassword.isEmpty() || (nextPassword.length() >= 8 && nextPassword.length() <= 63);
  if (nextPassword.length() == 64) { validPassword = true; for (unsigned i = 0; i < 64; ++i) if (!isxdigit(nextPassword[i])) validPassword = false; }
  if (nextSsid.isEmpty() || nextSsid.length() > 32 || !validPassword) { server.send(400, "text/plain", "Use a 1–32 byte SSID and valid Wi-Fi password"); return; }
  Preferences prefs; prefs.begin("pig-web", false); prefs.putString("ssid", nextSsid); prefs.putString("wifi-pass", nextPassword); prefs.end();
  ssid = nextSsid; password = nextPassword;
  resumeScan = state->scanningEnabled;
  if (state->scanningEnabled && dispatch) dispatch(UiAction::ToggleScanning);
  esp_wifi_scan_stop();
  pendingSwitch = true; switchAt = millis();
  server.send(200, "application/json", "{\"ok\":true}");
}
bool downloadable(const String& name) {
  if (name == "reconnect-tests.csv" || name == "pig-sightings-v1.bin" || name == "wigle-export.csv") return true;
  const unsigned prefix = name.startsWith("capture-") ? 8 : name.startsWith("run-") ? 4 : name.startsWith("tattle-") ? 7 : 0;
  if (!prefix || name.length() < prefix + 9) return false;
  for (unsigned i = prefix; i < prefix + 5; ++i) if (!isdigit(name[i])) return false;
  const String suffix = name.substring(prefix + 5);
  return suffix == ".csv" || (prefix == 8 && suffix == ".pcap");
}
void files() {
  if (!auth()) return;
  if (!state->sdAvailable) { server.send(200, "application/json", "{\"files\":[]}"); return; }
  File root = SD.open("/");
  if (!root) { server.send(503, "text/plain", "SD directory unavailable"); return; }
  startJson(); server.sendContent("{\"files\":["); bool first = true;
  File entry = root.openNextFile();
  while (entry) {
    String name = entry.name(); if (name.startsWith("/")) name.remove(0, 1);
    if (!entry.isDirectory() && downloadable(name)) {
      String row = first ? "" : ","; first = false;
      row += "{\"name\":" + quote(name.c_str()) + ",\"size\":" + String(entry.size()) + '}'; server.sendContent(row);
    }
    entry.close(); entry = root.openNextFile();
  }
  root.close(); server.sendContent("]}"); server.sendContent("");
}
void download() {
  if (!auth()) return;
  if (state->scanningEnabled || state->reconnectActive || state->historyLoading) { server.send(409, "text/plain", "Pause scanning and wait for history to load before downloading"); return; }
  String name = server.arg("name");
  if (!downloadable(name)) { server.send(400, "text/plain", "Invalid capture file name"); return; }
  SightingHistory::flush(*state);
  File file = SD.open((String("/") + name).c_str(), FILE_READ);
  if (!file || file.isDirectory()) { server.send(404, "text/plain", "File not found"); return; }
  server.sendHeader("Content-Disposition", String("attachment; filename=\"") + name + '"');
  server.streamFile(file, "application/octet-stream"); file.close();
}
void provision() {
  if (state->scanningEnabled && dispatch) dispatch(UiAction::ToggleScanning);
  PacketCapture::stop(*state); joining = false; state->webConnected = false; state->webProvisioning = true;
  WiFi.setAutoReconnect(false); WiFi.disconnect(false, false); WiFi.mode(WIFI_AP_STA);
  if (!WiFi.softAP(kSetupSsid, kSetupPassword, 6, false, 2)) strlcpy(state->webStatus, "Setup hotspot could not start", sizeof(state->webStatus));
  else strlcpy(state->webStatus, "Join setup hotspot to configure trusted Wi-Fi", sizeof(state->webStatus));
  strlcpy(state->webSsid, kSetupSsid, sizeof(state->webSsid));
  strlcpy(state->webUrl, "http://192.168.4.1/", sizeof(state->webUrl)); server.begin();
}
void connect() {
  server.stop(); MDNS.end(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), password.c_str());
  joining = true; joinSince = millis(); state->webProvisioning = state->webConnected = false;
  strlcpy(state->webSsid, ssid.c_str(), sizeof(state->webSsid));
  strlcpy(state->webStatus, "Joining trusted Wi-Fi", sizeof(state->webStatus)); state->webUrl[0] = 0; server.begin();
}
}  // namespace

void begin(AppState& app, void (*action)(UiAction)) {
  state = &app; dispatch = action;
  Preferences prefs; prefs.begin("pig-web", false);
  ssid = prefs.getString("ssid", ""); password = prefs.getString("wifi-pass", "");
  prefs.end(); app.webKey[0] = 0;
  strlcpy(app.webSsid, ssid.c_str(), sizeof(app.webSsid)); strlcpy(app.webStatus, "Web Wi-Fi disabled", sizeof(app.webStatus));
  host = "figlicious-"; for (const char* p = app.observerMac + (strlen(app.observerMac) >= 5 ? strlen(app.observerMac) - 5 : 0); *p; ++p) if (*p != ':') host += char(tolower(*p));
  const char* tracked[] = {"X-PIGlicious-Request", "Origin"}; server.collectHeaders(tracked, 2);
  server.on("/", HTTP_GET, [] {
    if (!auth()) return;
#if defined(FIGLICIOUS_LITTLE_PIG)
    recordDashboardVisit();
#endif
    server.sendHeader("Content-Security-Policy", "default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'");
    server.send_P(200, "text/html; charset=utf-8", kPigWebHtml);
  });
  server.on("/api/state", HTTP_GET, snapshot); server.on("/api/history", HTTP_GET, history);
  server.on("/api/tattle/start", HTTP_POST, tattleStart); server.on("/api/tattle/cancel", HTTP_POST, tattleCancel); server.on("/api/clients", HTTP_GET, clients);
  server.on("/api/trust", HTTP_POST, trust); server.on("/api/scan", HTTP_POST, scan); server.on("/api/wifi", HTTP_POST, configure);
  server.on("/api/favorite", HTTP_POST, favorite); server.on("/api/watchlist", HTTP_POST, watchlist);
  server.on("/api/lab/confirm", HTTP_POST, confirmLab);
  server.on("/api/files", HTTP_GET, files); server.on("/api/file", HTTP_GET, download);
  server.onNotFound([] { if (auth()) server.send(404, "text/plain", "Not found"); });
}
void toggle(AppState& app) {
  app.webEnabled = !app.webEnabled;
  if (!app.webEnabled) {
    server.stop(); MDNS.end(); pendingSwitch = joining = false; WiFi.setAutoReconnect(false);
    WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); WiFi.disconnect(false, false);
    wifi_config_t clear = {}; esp_wifi_set_config(WIFI_IF_STA, &clear);
    app.webConnected = app.webProvisioning = false; strlcpy(app.webStatus, "Web Wi-Fi disabled", sizeof(app.webStatus)); app.webUrl[0] = 0;
  } else if (ssid.isEmpty()) provision(); else connect();
}
bool connecting() { return state && state->webEnabled && (joining || pendingSwitch || state->webProvisioning); }
void poll(AppState& app) {
  if (!app.webEnabled) return;
  server.handleClient();
  if (pendingSwitch && millis() - switchAt >= 700 && !app.wifiScanInProgress && !app.bleScanInProgress) { pendingSwitch = false; connect(); }
  if (millis() - lastStatus < 500) return; lastStatus = millis();
  if (!app.webProvisioning && WiFi.status() == WL_CONNECTED) {
    if (!app.webConnected) {
      app.webConnected = true; joining = false; MDNS.begin(host.c_str()); MDNS.addService("http", "tcp", 80);
      String url = String("http://") + WiFi.localIP().toString() + '/'; strlcpy(app.webUrl, url.c_str(), sizeof(app.webUrl));
      strlcpy(app.webStatus, "Connected / background scans enabled", sizeof(app.webStatus));
      Serial.printf("Dashboard: %s (http://%s.local/)\n", app.webUrl, host.c_str());
      if (resumeScan && dispatch && !app.scanningEnabled) dispatch(UiAction::ToggleScanning); resumeScan = false;
    }
  } else if (!app.webProvisioning && app.webConnected) {
    app.webConnected = false; joining = true; joinSince = millis(); strlcpy(app.webStatus, "Wi-Fi link lost / reconnecting", sizeof(app.webStatus));
  }
  if (joining && millis() - joinSince > 20000 && !pendingSwitch && !app.tattle.active) provision();
}
}  // namespace PigWeb
