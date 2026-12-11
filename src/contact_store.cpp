#include "contact_store.h"
#include "sighting_history.h"
#include "client_facts.h"
#include "network_marks.h"
#include <Arduino.h>
#include <Preferences.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#if defined(FIGLICIOUS_LITTLE_PIG)
#include "oui_alert.h"
#include <array>
#endif

namespace ContactStore {
#if defined(FIGLICIOUS_LITTLE_PIG)
namespace {
constexpr std::array<OuiAlertRule, 0> kOuiRules{};
}
#endif
int observe(AppState& state, ContactProtocol protocol, bool isClient,
            const char* name, const char* address, const char* parentBssid,
            int rssi, uint8_t channel, WifiSecurity security) {
  int index = -1;
  for (uint8_t i = 0; i < state.contactCount; ++i)
    if (state.contacts[i].protocol == protocol && state.contacts[i].isClient == isClient && !strcasecmp(state.contacts[i].address, address)) { index = i; break; }
  const bool newContact = index < 0;
  if (index < 0) {
    if (state.contactCount < kMaxContacts) index = state.contactCount++;
    else {
      index = 0;
      for (uint8_t i = 1; i < state.contactCount; ++i)
        if (millis() - state.contacts[i].lastSeenMs > millis() - state.contacts[index].lastSeenMs) index = i;
      ++state.cacheEvictions;
    }
    state.contacts[index] = ContactObservation{};
    state.contacts[index].protocol = protocol; state.contacts[index].isClient = isClient;
    state.contacts[index].firstSeenMs = millis();
    strlcpy(state.contacts[index].address, address, sizeof(state.contacts[index].address));
  }
  auto& entry = state.contacts[index];
  if (newContact && protocol == ContactProtocol::Wifi && !isClient) {
    char key[14];
    if (favoriteKey(address, key)) {
      Preferences marks;
      if (marks.begin("fig-marks", true)) { entry.starred = marks.getBool(key, false); marks.end(); }
    }
  }
  entry.ouiWatched = protocol == ContactProtocol::Wifi && !isClient && watchedOui(address, state.watchedOuis);
#if defined(FIGLICIOUS_LITTLE_PIG)
  if (newContact) {
    if (protocol == ContactProtocol::Wifi && !isClient) ++state.newNetworkEvents;
    const char* label = matchOuiAlert(address, kOuiRules.data(), kOuiRules.size());
    if (label) {
      strlcpy(state.ouiAlertLabel, label, sizeof(state.ouiAlertLabel));
      state.ouiAlertUntilMs = millis() + 8000;
      ++state.ouiAlertEvents;
    }
  }
#endif
  if (name && name[0]) strlcpy(entry.name, name, sizeof(entry.name));
  else if (!entry.name[0]) strlcpy(entry.name, address, sizeof(entry.name));
  if (parentBssid && parentBssid[0]) {
    if (strcasecmp(entry.parentBssid, parentBssid)) {
      entry.deviceName[0] = entry.ipAddress[0] = entry.nameSource[0] = entry.ipSource[0] = 0;
      entry.clientFactsLoaded = false;
    }
    strlcpy(entry.parentBssid, parentBssid, sizeof(entry.parentBssid));
  }
  if (isClient) ClientFacts::load(state, entry);
  if (isClient && entry.deviceName[0]) strlcpy(entry.name, entry.deviceName, sizeof(entry.name));
  entry.rssiDbm = rssi < -127 ? -127 : rssi > 0 ? 0 : rssi;
  if (entry.rssiDbm > entry.bestRssiDbm) entry.bestRssiDbm = entry.rssiDbm;
  entry.channel = channel; entry.security = security;
  if (entry.sightings < UINT16_MAX) ++entry.sightings;
  entry.lastSeenMs = millis();
  entry.hasLocation = state.gps.hasFix && state.gps.receiverDetected && millis() - state.gps.lastFixMs <= 4000;
  entry.observedUtc[0] = 0;
  if (entry.hasLocation) { entry.latitude = state.gps.latitude; entry.longitude = state.gps.longitude; }
  if (state.gps.utcValid && millis() - state.gps.utcUpdatedMs <= 4000)
    snprintf(entry.observedUtc, sizeof(entry.observedUtc), "%s %s", state.gps.utcDate, state.gps.utcTime);
  ++state.observations;
  SightingHistory::observe(state, entry);
  return index;
}
}  // namespace ContactStore
