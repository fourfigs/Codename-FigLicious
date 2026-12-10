#include "sighting_history.h"
#include <Arduino.h>
#include <SD.h>
#include <Preferences.h>
#include "hardware_profile.h"
#include <esp_heap_caps.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <ctype.h>
#include <stdlib.h>

namespace SightingHistory {
namespace {
struct Header { uint32_t magic, version, recordSize, crc; };
struct Index { char address[18]; DeviceKind kind; uint8_t flags; uint32_t offset, lastSeenMs; };
struct Cached { SightingRecord record; uint32_t slot, lastSeenMs, countedMs, savedMs, touchedMs; bool used, dirty, immediate; };
Index* index = nullptr;
Cached* cache = nullptr;
uint32_t capacity = 0, cacheSize = 0, endOffset = 0, replayOffset = 0, sequence = 0, session = 0;
uint32_t lastPoll = 0, lastPig = 0;
File journal;
constexpr char path[] = "/pig-sightings-v1.bin";
constexpr uint32_t magic = 0x48474950;

uint32_t crc(const void* data, size_t length) {
  uint32_t value = 0xffffffff;
  const auto* p = static_cast<const uint8_t*>(data);
  while (length--) { value ^= *p++; for (unsigned i = 0; i < 8; ++i) value = (value >> 1) ^ (0xedb88320 & (0u - (value & 1))); }
  return ~value;
}
int find(DeviceKind kind, const char* address, bool reserve, AppState* state = nullptr) {
  if (!index || !capacity) return -1;
  uint32_t hash = 2166136261u ^ uint8_t(kind);
  for (const char* p = address; *p; ++p) hash = (hash ^ uint8_t(toupper(*p))) * 16777619u;
  for (uint32_t i = 0; i < capacity; ++i) {
    const uint32_t at = (hash + i) % capacity;
    if (!index[at].address[0]) {
      if (!reserve) return -1;
      strlcpy(index[at].address, address, sizeof(index[at].address)); index[at].kind = kind;
      index[at].offset = UINT32_MAX;
      if (state) ++state->knownDevices;
      return at;
    }
    if (index[at].kind == kind && !strcasecmp(index[at].address, address)) return at;
  }
  if (state) state->historyFull = true;
  return -1;
}
void summary(AppState& state, uint32_t slot, const SightingRecord& record) {
  const uint8_t previous = index[slot].flags;
  const uint8_t flags = (record.encounters > 1 || record.sessions > 1 ? 1 : 0) | (needsReview(record) ? 2 : 0);
  if ((flags & 1) && !(previous & 1)) ++state.repeatDevices;
  if (!(flags & 1) && (previous & 1) && state.repeatDevices) --state.repeatDevices;
  if ((flags & 2) && !(previous & 2)) ++state.reviewDevices;
  if (!(flags & 2) && (previous & 2) && state.reviewDevices) --state.reviewDevices;
  index[slot].flags = flags;
}
bool read(uint32_t offset, SightingRecord& record) {
  return journal && journal.seek(offset) && journal.read(reinterpret_cast<uint8_t*>(&record), sizeof(record)) == sizeof(record) &&
      record.address[17] == 0 && record.name[32] == 0 && record.parentBssid[17] == 0 && uint8_t(record.kind) <= 2 &&
      record.crc == crc(&record, offsetof(SightingRecord, crc));
}
bool save(AppState& state, Cached& entry) {
  if (!entry.dirty) return true;
  entry.record.sequence = ++sequence;
  entry.record.crc = crc(&entry.record, offsetof(SightingRecord, crc));
  if (!journal || !journal.seek(endOffset) || journal.write(reinterpret_cast<const uint8_t*>(&entry.record), sizeof(entry.record)) != sizeof(entry.record)) {
    state.historyWriteFailed = true; return false;
  }
  journal.flush();
  if (journal.getWriteError()) { state.historyWriteFailed = true; return false; }
  index[entry.slot].offset = endOffset; endOffset += sizeof(entry.record);
  entry.dirty = entry.immediate = false; entry.savedMs = millis();
  ++state.historyRevision;
  return true;
}
Cached* load(AppState& state, uint32_t slot) {
  Cached* chosen = nullptr;
  for (uint32_t i = 0; i < cacheSize; ++i) {
    if (cache[i].used && cache[i].slot == slot) return &cache[i];
    if (!cache[i].used) { chosen = &cache[i]; break; }
    if (!chosen || millis() - cache[i].touchedMs > millis() - chosen->touchedMs) chosen = &cache[i];
  }
  if (!chosen || (chosen->used && !save(state, *chosen))) return nullptr;
  memset(chosen, 0, sizeof(*chosen)); chosen->slot = slot; chosen->used = true;
  chosen->record.bestRssi = chosen->record.lastRssi = -127;
  if (index[slot].offset != UINT32_MAX) {
    if (!read(index[slot].offset, chosen->record)) { chosen->used = false; state.historyWriteFailed = true; return nullptr; }
  } else {
    chosen->record.kind = index[slot].kind;
    strlcpy(chosen->record.address, index[slot].address, sizeof(chosen->record.address));
  }
  chosen->touchedMs = millis(); return chosen;
}
void pig(AppState& state) {
  if (millis() - lastPig < 1000) return;
  lastPig = millis();
  const char* mood = "sleepy"; const char* message = "Resting. Your sightings stay local.";
  if (state.historyLoading) { mood = "remembering"; message = "Remembering previous sightings."; }
  else if (state.captureWriteFailed || state.historyWriteFailed) { mood = "concerned"; message = "Storage needs attention. Check capture and history."; }
  else if (state.reviewDevices) { mood = "watchful"; message = "Repeated sightings to review. Familiar is not proof."; }
  else if (state.reconnectActive || state.monitoringActive) { mood = "focused"; message = "Watching your selected lab target."; }
  else if (state.scanningEnabled) { mood = "curious"; message = "Sniffing signals. Building your local sighting history."; }
  else if (state.webConnected) { mood = "social"; message = "PIG-licious is connected. The dashboard is ready."; }
  strlcpy(state.pigMood, mood, sizeof(state.pigMood)); strlcpy(state.pigMessage, message, sizeof(state.pigMessage));
  state.pigLevel = state.knownDevices >= 100 ? 3 : state.knownDevices >= 10 ? 2 : 1;
}
}  // namespace

DeviceKind kindOf(const ContactObservation& contact) {
  return contact.protocol == ContactProtocol::Ble ? DeviceKind::Ble : contact.isClient ? DeviceKind::WifiClient : DeviceKind::WifiAp;
}
bool needsReview(const SightingRecord& record) {
  if (record.trusted || record.locations < 3) return false;
  const bool span = record.firstEpoch && record.lastEpoch >= record.firstEpoch && record.lastEpoch - record.firstEpoch >= 1800;
  return record.sessions >= 3 || (record.encounters >= 4 && span);
}
void begin(AppState& state) {
  if (journal) journal.close();
  state.historyReady = state.historyLoading = state.historyWriteFailed = state.historyFull = false;
  state.knownDevices = state.repeatDevices = state.reviewDevices = 0;
  if (!state.sdAvailable) return;
  if (!index) {
    capacity = 4096; index = static_cast<Index*>(heap_caps_calloc(capacity, sizeof(Index), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!index) { capacity = 256; index = static_cast<Index*>(calloc(capacity, sizeof(Index))); }
    cacheSize = 64; cache = static_cast<Cached*>(heap_caps_calloc(cacheSize, sizeof(Cached), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!cache) { cacheSize = 16; cache = static_cast<Cached*>(calloc(cacheSize, sizeof(Cached))); }
  }
  if (!index || !cache) { state.historyWriteFailed = true; return; }
  memset(index, 0, capacity * sizeof(Index)); memset(cache, 0, cacheSize * sizeof(Cached));
  if (!session) { Preferences prefs; prefs.begin(kHistoryPreferencesNamespace, false); session = prefs.getUInt("session", 0) + 1; if (!session) session = 1; prefs.putUInt("session", session); prefs.end(); }
  const bool exists = SD.exists(path);
  journal = SD.open(path, exists ? "r+" : "w+");
  if (!journal) { state.historyWriteFailed = true; return; }
  Header header = {magic, 1, sizeof(SightingRecord), 0};
  header.crc = crc(&header, offsetof(Header, crc));
  if (!exists) {
    if (journal.write(reinterpret_cast<const uint8_t*>(&header), sizeof(header)) != sizeof(header)) { state.historyWriteFailed = true; journal.close(); return; }
    journal.flush();
  } else {
    Header stored = {};
    if (journal.read(reinterpret_cast<uint8_t*>(&stored), sizeof(stored)) != sizeof(stored) || memcmp(&stored, &header, sizeof(header))) { state.historyWriteFailed = true; journal.close(); return; }
  }
  if (journal.size() < sizeof(Header)) { state.historyWriteFailed = true; journal.close(); return; }
  endOffset = sizeof(Header) + (journal.size() - sizeof(Header)) / sizeof(SightingRecord) * sizeof(SightingRecord);
  replayOffset = sizeof(Header); sequence = 0;
  state.historyLoading = true;
}
void observe(AppState& state, ContactObservation& contact) {
  if (!state.historyReady || state.historyWriteFailed) return;
  const int slot = find(kindOf(contact), contact.address, true, &state);
  if (slot < 0) return;
  Cached* entry = load(state, slot); if (!entry) return;
  auto& record = entry->record;
  const uint32_t now = millis();
  const bool newSession = record.session != session;
  const bool newEncounter = newSession || (index[slot].lastSeenMs && now - index[slot].lastSeenMs >= 600000);
  if (newSession) { ++record.sessions; record.session = session; entry->immediate = true; }
  if (newEncounter) { ++record.encounters; entry->immediate = true; }
  entry->lastSeenMs = entry->touchedMs = now;
  index[slot].lastSeenMs = now;
  if (newEncounter || !entry->countedMs || now - entry->countedMs >= 30000) {
    ++record.observations; entry->countedMs = now; entry->dirty = true;
    strlcpy(record.name, contact.name, sizeof(record.name)); strlcpy(record.parentBssid, contact.parentBssid, sizeof(record.parentBssid));
    record.lastRssi = contact.rssiDbm; record.channel = contact.channel;
    if (contact.rssiDbm > record.bestRssi) record.bestRssi = contact.rssiDbm;
    if (state.gps.utcValid && now - state.gps.utcUpdatedMs <= 4000) {
      record.lastEpoch = state.gps.utcEpochSeconds + (now - state.gps.utcUpdatedMs) / 1000;
      if (!record.firstEpoch) record.firstEpoch = record.lastEpoch;
    }
    if (contact.hasLocation) {
      record.latitude = contact.latitude; record.longitude = contact.longitude;
      bool separate = state.gps.satellites >= 4 && state.gps.hdop > 0 && state.gps.hdop <= 3;
      for (uint8_t i = 0; i < record.placeCount && i < 8; ++i) {
        const double dy = (record.latitude - record.placeLatitude[i]) * 111195.0;
        const double dx = (record.longitude - record.placeLongitude[i]) * 111195.0 * cos(record.latitude * 0.01745329252);
        if (dx * dx + dy * dy < 300.0 * 300.0) separate = false;
      }
      if (separate && record.placeCount < 8) {
        record.placeLatitude[record.placeCount] = record.latitude; record.placeLongitude[record.placeCount++] = record.longitude;
        record.locations = record.placeCount;
      }
      record.hasLocation = true;
    }
    if (!strcasecmp(contact.address, state.observerMac)) record.trusted = 1;
  }
  summary(state, slot, record);
  contact.encounters = record.encounters; contact.sessions = record.sessions; contact.locations = record.locations;
  contact.trusted = record.trusted; contact.review = needsReview(record);
}
bool setTrusted(AppState& state, DeviceKind kind, const char* address, bool trusted) {
  const int slot = find(kind, address, false); if (slot < 0 || !state.historyReady) return false;
  Cached* entry = load(state, slot); if (!entry) return false;
  entry->record.trusted = trusted; entry->dirty = entry->immediate = true; summary(state, slot, entry->record);
  for (uint8_t i = 0; i < state.contactCount; ++i) if (kindOf(state.contacts[i]) == kind && !strcasecmp(state.contacts[i].address, address)) {
    state.contacts[i].trusted = trusted; state.contacts[i].review = needsReview(entry->record);
  }
  return save(state, *entry);
}
bool next(uint32_t& cursor, SightingRecord& record) {
  while (cursor < capacity) {
    const uint32_t at = cursor++;
    if (!index[at].address[0]) continue;
    for (uint32_t i = 0; i < cacheSize; ++i) if (cache[i].used && cache[i].slot == at) { record = cache[i].record; return true; }
    if (index[at].offset != UINT32_MAX && read(index[at].offset, record)) return true;
  }
  return false;
}
void flush(AppState& state) { if (cache && state.historyReady) for (uint32_t i = 0; i < cacheSize; ++i) if (cache[i].used && !save(state, cache[i])) break; }
void poll(AppState& state) {
  pig(state);
  if (state.historyLoading) {
    for (unsigned batch = 0; batch < 8 && replayOffset < endOffset; ++batch) {
      SightingRecord record;
      if (read(replayOffset, record)) {
        const int slot = find(record.kind, record.address, true, &state);
        if (slot >= 0) { index[slot].offset = replayOffset; summary(state, slot, record); }
        if (record.sequence > sequence) sequence = record.sequence;
      }
      replayOffset += sizeof(SightingRecord);
    }
    if (replayOffset >= endOffset) { state.historyLoading = false; state.historyReady = true; for (uint8_t i = 0; i < state.contactCount; ++i) observe(state, state.contacts[i]); }
    return;
  }
  if (!state.historyReady || state.historyWriteFailed || millis() - lastPoll < 100) return;
  lastPoll = millis();
  for (uint32_t i = 0; i < cacheSize; ++i) if (cache[i].used && cache[i].dirty && (cache[i].immediate || millis() - cache[i].savedMs >= 10000)) { save(state, cache[i]); break; }
}
}  // namespace SightingHistory
