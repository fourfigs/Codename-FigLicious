#pragma once
#include <cstddef>
#include <cstdint>
#include <algorithm>
constexpr int D0=1,D1=0,D2=25,D3=7,D4=23,D5=24,D6=11,D7=12,D8=8,D9=9,D10=10;
constexpr int OUTPUT=1, INPUT_PULLUP=2, HIGH=1, LOW=0;
inline uint32_t hostMillis = 120000;
inline int hostPins[64] = {};
inline int hostReadBits[16] = {}, hostReadIndex = 0;
inline uint32_t millis() { return hostMillis; }
inline void delay(uint32_t ms) { hostMillis += ms; }
inline void delayMicroseconds(uint32_t) {}
inline void yield() {}
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int value) { if (pin >= 0) hostPins[pin] = value; }
inline int digitalRead(int) { return hostReadBits[hostReadIndex++]; }
