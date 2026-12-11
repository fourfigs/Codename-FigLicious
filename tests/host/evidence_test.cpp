#include "handshake_evidence.h"
#include "network_marks.h"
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
  puts("Evidence: ordered replay-matched handshake and network marks passed");
}
