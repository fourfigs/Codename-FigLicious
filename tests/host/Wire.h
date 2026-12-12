#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

class TwoWire {
 public:
  bool begin(int sda, int scl, uint32_t frequency) { sdaPin=sda; sclPin=scl; hz=frequency; return beginOk; }
  void end() {}
  void setTimeOut(uint16_t timeout) { timeoutMs=timeout; }
  void beginTransmission(uint8_t address) { lastAddress=address; ++transmissions; }
  size_t write(uint8_t value) { ++writes; data.push_back(value); return 1; }
  uint8_t endTransmission() { return lastAddress == 0x3c && reject3c ? 4 : endStatus; }
  int sdaPin=-1, sclPin=-1;
  uint32_t hz=0, transmissions=0, writes=0;
  uint16_t timeoutMs=0;
  uint8_t lastAddress=0, endStatus=0;
  bool beginOk=true, reject3c=false;
  std::vector<uint8_t> data;
};

inline TwoWire Wire;
