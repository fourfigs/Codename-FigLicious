// Visual preview fixtures only. This does not initialize radios or run tests.
#include <Arduino.h>
#include <SPI.h>
#include <stdio.h>
#include <string.h>
#include "ui.h"

int main() {
  SPIClass spi; BoardPins pins; WardriverUI ui; AppState state;
  spi.dcPin = pins.tftDc;
  ui.begin(spi, pins);
  state.labAcknowledged = state.touchCalibrated = true;
  state.scanningEnabled = state.wifiReady = state.sdAvailable = state.bleAvailable = true;
  state.captureReady = state.captureActive = true;
  state.gps.hasFix = state.gps.receiverDetected = state.gps.receiverConfigured = true;
  state.gps.latitude = 37.7749; state.gps.longitude = -122.4194;
  state.gps.satellites = 11; state.gps.hdop = 0.8;
  state.gps.altitudeMeters = 18.4;
  strcpy(state.gps.utcDate, "2026-12-08"); strcpy(state.gps.utcTime, "20:42:16");
  strcpy(state.observerMac, "02:AA:BB:CC:DD:EE");
  strcpy(state.logPath, "/run-00012.csv");
  state.knownDevices = 143; state.repeatDevices = 8; state.reviewDevices = 1;
  strcpy(state.pigMood, "watchful"); strcpy(state.pigMessage, "One repeated sighting to review. Familiar is not proof."); state.pigLevel = 3;
  state.contacts[3].isClient = true;
  state.observations = 1268; state.scanCount = 24;
  state.capturedFrames = 18462; state.captureDropped = 12;
  state.captureEapol = 18; state.capturePmkids = 2;
  state.loggedRows = 1240; state.unlocatedRows = 28; state.distanceMeters = 1460;
  const char* names[] = {"NEON_SWINE_LAB", "PIGPEN_5G", "CYBER_SNOUT_IOT", "SWINE_SENSOR_07", "LAB_TABLET", "PIGLET_BEACON"};
  state.contactCount = 6;
  for (unsigned i = 0; i < state.contactCount; ++i) {
    auto& c = state.contacts[i]; strcpy(c.name, names[i]);
    snprintf(c.address, sizeof(c.address), "02:10:20:30:40:%02X", i + 1);
    c.protocol = i < 3 ? ContactProtocol::Wifi : ContactProtocol::Ble;
    c.channel = i == 1 ? 36 : 6;
    c.rssiDbm = -38 - i * 7; c.bestRssiDbm = c.rssiDbm + 2;
    c.security = WifiSecurity::Wpa2; c.sightings = 12 + i;
    c.apTimerSeen = i < 3; c.advertisedTsfUs = 93784000000ULL;
    c.hiddenSsid = i == 0; c.ssidResolved = i == 0;
    c.lastSeenMs = hostMillis - 500;
    c.encounters = i == 3 ? 6 : 1; c.sessions = i == 3 ? 3 : 1; c.locations = i == 3 ? 4 : 1; c.review = i == 3;
    if (i == 3) { c.protocol = ContactProtocol::Wifi; c.isClient = true; strcpy(c.parentBssid, "02:10:20:30:40:01"); }
    c.hasLocation = true; c.latitude = state.gps.latitude; c.longitude = state.gps.longitude;
  }
  strcpy(state.contacts[3].deviceName, "Lab tablet"); strcpy(state.contacts[3].ipAddress, "192.0.2.42");
  ui.drawLoading(state, 4); spi.save("docs/ui/pig-loading.ppm");
  state.wifiScanInProgress = true;
  ui.draw(state, true); spi.save("docs/ui/pig-hunt.ppm");
  ui.handleTouch(100, 55, 0, state);
  ui.draw(state, true); spi.save("docs/ui/pig-targets.ppm");
  ui.handleTouch(240, 110, 0, state);
  ui.handleTouch(180, 95, 0, state);
  state.wifiScanInProgress = false; state.monitoringActive = true; state.captureChannel = 6;
  strcpy(state.monitorSsid, names[0]); strcpy(state.monitorBssid, state.contacts[0].address);
  strcpy(state.monitorStation, "FF:FF:FF:FF:FF:FF");
  state.monitorFrames = 428; state.monitorEapol = 8; state.monitorPmkids = 1;
  state.monitorKeyFrames[0] = 2; state.monitorKeyFrames[1] = 2;
  state.monitorKeyFrames[2] = 2; state.monitorKeyFrames[3] = 2;
  state.monitorApEstimateAvailable = true;
  state.monitorApLatitude = 37.774916; state.monitorApLongitude = -122.419397;
  state.monitorApEstimateRssi = -36;
  state.labStationCount = 1;
  strcpy(state.labStations[0].bssid, state.monitorBssid);
  strcpy(state.labStations[0].address, "02:11:22:33:44:55");
  state.labStations[0].lastSeenMs = hostMillis;
  ui.draw(state, true); spi.save("docs/ui/pig-ap-monitor.ppm");
  ui.handleTouch(200, 188, 0, state);
  strcpy(state.monitorStation, state.labStations[0].address);
  ui.draw(state, true); spi.save("docs/ui/pig-client-monitor.ppm");
  ui.handleTouch(260, 55, 0, state);
  ui.draw(state, true); spi.save("docs/ui/pig-report.ppm");
  ui.handleTouch(180, 55, 0, state);
  ui.draw(state, true); spi.save("docs/ui/pig-gps.ppm");
  ui.handleTouch(20, 20, 0, state);
  ui.draw(state, true); spi.save("docs/ui/pig-pigotchi.ppm");
  ui.handleTouch(20, 20, 0, state);
  ui.handleTouch(100, 55, 0, state);
  ui.handleTouch(240, 110, 0, state);
  ui.handleTouch(380, 95, 0, state);
  state.tattle.completed = true; state.tattle.wasHidden = true; state.tattle.evidenceCount = 1;
  strcpy(state.tattle.bssid, state.contacts[0].address); strcpy(state.tattle.ssid, "NEON_SWINE_LAB");
  ui.draw(state, true); spi.save("docs/ui/pig-tattle-tale.ppm");
  return 0;
}
