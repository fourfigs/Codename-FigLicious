#pragma once
#include "Arduino.h"
#include <cassert>
#include <cstdio>
constexpr int MSBFIRST=1, SPI_MODE0=0;
struct SPISettings { SPISettings(uint32_t,int,int) {} };
class SPIClass {
 public:
  uint16_t pixels[480 * 320] = {};
  uint8_t cmd=0, args[4] = {}; int argCount=0;
  int x0=0, y0=0, x1=479, y1=319, x=0, y=0;
  size_t writes=0;
  uint16_t displayId=0x7796;
  int dcPin=D3;
  void begin(int,int,int,int) {}
  void beginTransaction(SPISettings) {}
  void endTransaction() {}
  uint8_t transfer(uint8_t v) {
    if (!hostPins[dcPin]) { cmd=v; argCount=0; if (cmd==0x2C) { x=x0; y=y0; } }
    else if (cmd==0xD3) {
      const int index=argCount++;
      return index==2 ? displayId >> 8 : index==3 ? displayId & 0xff : 0;
    }
    else if (cmd==0x2A || cmd==0x2B) {
      assert(argCount < 4); args[argCount++]=v;
      if (argCount==4) {
        const int lo=args[0]*256+args[1], hi=args[2]*256+args[3];
        assert(lo<=hi && lo>=0);
        if (cmd==0x2A) { assert(hi<480); x0=lo; x1=hi; }
        else { assert(hi<320); y0=lo; y1=hi; }
      }
    }
    return 0;
  }
  void transfer16(uint16_t v) {
    assert(cmd==0x2C && hostPins[dcPin]);
    assert(x>=x0 && x<=x1 && y>=y0 && y<=y1);
    pixels[y*480+x]=v; ++writes;
    if (++x>x1) { x=x0; ++y; }
  }
  void writePixels(const void* data, uint32_t bytes) {
    assert(bytes%2==0);
    const auto* p=static_cast<const uint16_t*>(data);
    for (uint32_t i=0;i<bytes/2;++i) transfer16(p[i]);
  }
  void save(const char* path) {
    FILE* file=fopen(path,"wb"); assert(file);
    fprintf(file,"P6\n480 320\n255\n");
    for (auto c:pixels) {
      const unsigned char rgb[]={static_cast<unsigned char>(((c>>11)&31)*255/31),
        static_cast<unsigned char>(((c>>5)&63)*255/63),static_cast<unsigned char>((c&31)*255/31)};
      fwrite(rgb,1,3,file);
    }
    fclose(file);
  }
};
