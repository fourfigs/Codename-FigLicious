#include "handshake_evidence.h"
#include "network_marks.h"
#include "cyd_ble_observations.h"
#include <cassert>
#include <cstring>
#include <cstdio>

int main() {
  HandshakeEvidence exchange;
  assert(!exchange.observe(1, "0000000000000001", 100));
  assert(!exchange.observe(2, "0000000000000001", 200));
  assert(!exchange.observe(3, "0000000000000002", 300));
  assert(exchange.observe(4, "0000000000000002", 400));
  assert(!exchange.observe(1, "0000000000000003", 1000));
  assert(!exchange.observe(2, "0000000000000004", 1100));
  assert(!exchange.observe(3, "0000000000000005", 1200));
  assert(!exchange.observe(4, "0000000000000005", 1300));
  assert(!exchange.observe(1, "0000000000000003", 2000));
  assert(!exchange.observe(2, "0000000000000003", 33001));
  assert(!exchange.observe(3, "bad", 33100));
  assert(!exchange.observe(1, "0000000000000009", 34000));
  assert(!exchange.observe(2, "0000000000000009", 34100));
  assert(!exchange.observe(2, "0000000000000009", 34200));
  assert(!exchange.observe(3, "000000000000000a", 34300));
  assert(!exchange.observe(3, "000000000000000a", 34400));
  assert(exchange.observe(4, "000000000000000a", 34500));
  assert(!exchange.observe(1, "0000000000000010", 35000));
  assert(!exchange.observe(2, "0000000000000010", 35100));
  assert(!exchange.observe(3, "000000000000000f", 35200));
  assert(!exchange.observe(4, "000000000000000f", 35300));
  char key[14];
  assert(favoriteKey("02:AA:BB:CC:DD:EE", key));
  assert(!strcmp(key, "f02AABBCCDDEE"));
  assert(watchedOui("02:AA:BB:CC:DD:EE", "02AABB,123456"));
  assert(!watchedOui("02:AA:BB:CC:DD:EE", "02AABC,123456"));
  CydBleObservations observations;
  uint8_t address[6] = {2, 1, 2, 3, 4, 0};
  const uint8_t shortName[] = {4, 0x08, 'F', 'I', 'G'};
  const uint8_t completeName[] = {6, 0x09, 'F', 'I', 'G', 'G', 'Y'};
  const uint8_t truncated[] = {9, 0x09, 'X'};
  observations.observe(address, -50, shortName, sizeof(shortName));
  observations.observe(address, -40, completeName, sizeof(completeName));
  observations.observe(address, -30, truncated, sizeof(truncated));
  assert(observations.size() == 1 && !strcmp(observations[0].name, "FIGGY") && observations[0].rssi == -30);
  for (size_t i = 1; i < CydBleObservations::kCapacity + 2; ++i) {
    address[5] = i;
    observations.observe(address, -60, nullptr, 0);
  }
  assert(observations.size() == CydBleObservations::kCapacity && observations.dropped() == 2);
  observations.clear();
  assert(observations.size() == 0 && observations.dropped() == 0);
  puts("Evidence: ordered replay-matched handshake and network marks passed");
}
