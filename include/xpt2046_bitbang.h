#pragma once

#include <Arduino.h>

inline uint16_t readXpt2046(int cs, int clk, int mosi, int miso, uint8_t command) {
  digitalWrite(cs, LOW);
  for (uint8_t mask = 0x80; mask; mask >>= 1) {
    digitalWrite(mosi, (command & mask) ? HIGH : LOW);
    delayMicroseconds(2);
    digitalWrite(clk, HIGH);
    delayMicroseconds(2);
    digitalWrite(clk, LOW);
  }
  uint16_t value = 0;
  for (uint8_t i = 0; i < 16; ++i) {
    delayMicroseconds(2);
    digitalWrite(clk, HIGH);
    delayMicroseconds(2);
    value = static_cast<uint16_t>((value << 1) | (digitalRead(miso) == HIGH));
    digitalWrite(clk, LOW);
  }
  digitalWrite(cs, HIGH);
  return (value >> 3) & 0x0fff;
}
