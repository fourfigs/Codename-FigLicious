#pragma once
#include <cstddef>
#include <cstdint>

class TwoWire {
 public:
  bool begin(int sda, int scl, uint32_t frequency) { sdaPin=sda; sclPin=scl; hz=frequency; return true; }
  void beginTransmission(uint8_t address) { lastAddress=address; ++transmissions; }
  size_t write(uint8_t) { ++writes; return 1; }
  uint8_t endTransmission() { return endStatus; }
  int sdaPin=-1, sclPin=-1;
  uint32_t hz=0, transmissions=0, writes=0;
  uint8_t lastAddress=0, endStatus=0;
};

inline TwoWire Wire;
