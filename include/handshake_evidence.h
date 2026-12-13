#pragma once

#include <stdint.h>
#include <string.h>

// Ordered four-way exchange hints from one AP/client pair. A full result needs
// matching M1/M2 and M3/M4 replay counters within one short observation window.
struct HandshakeEvidence {
  uint8_t stage = 0;
  uint32_t lastMs = 0;
  char firstReplay[17] = {}, secondReplay[17] = {};

  bool observe(uint8_t message, const char* replay, uint32_t nowMs) {
    if (!replay || strlen(replay) != 16) { stage = 0; return false; }
    if (stage && nowMs - lastMs > 30000U) stage = 0;
    if (message == 1 && stage == 2 && !strcmp(firstReplay, replay)) {
      // Retransmission of M1 does not invalidate an already observed M2.
    } else if (message == 2 && stage == 2 && !strcmp(firstReplay, replay)) {
    } else if (message == 3 && stage == 3 && !strcmp(secondReplay, replay)) {
    } else if (message == 1) {
      stage = 1;
      memcpy(firstReplay, replay, 17);
    } else if (message == 2 && stage == 1 && !strcmp(firstReplay, replay)) {
      stage = 2;
    } else if (message == 3 && stage == 2 && strcmp(firstReplay, replay) < 0) {
      stage = 3;
      memcpy(secondReplay, replay, 17);
    } else if (message == 4 && stage == 3 && !strcmp(secondReplay, replay)) {
      stage = 0;
      lastMs = nowMs;
      return true;
    } else {
      stage = 0;
    }
    lastMs = nowMs;
    return false;
  }
};
