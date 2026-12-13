#pragma once

#include <Arduino.h>

struct BoardPins {
#if defined(FIGLICIOUS_NM_C5_CYD)
  // NM-CYD-C5: TFT, XPT2046 and microSD share SPI2.
  int8_t spiSck = 6, spiMiso = 2, spiMosi = 7;
  int8_t tftCs = 23, tftDc = 24, tftReset = -1, tftBacklight = 25;
  int8_t touchCs = 1, touchIrq = -1;
  int8_t touchSck = -1, touchMiso = -1, touchMosi = -1;
  int8_t sdCs = 10, sdSck = 6, sdMiso = 2, sdMosi = 7;
  int8_t gpsRx = 5, gpsTx = -1;
  int8_t nrfCe = -1, nrfCsn = -1, ccCs = -1;
#elif defined(FIGLICIOUS_CYD28)
  // ESP32-2432S028. GPIO35 is input-only.
  int8_t spiSck = 14, spiMiso = 12, spiMosi = 13;
  int8_t tftCs = 15, tftDc = 2, tftReset = -1, tftBacklight = 21;
  int8_t touchCs = 33, touchIrq = 36;
  int8_t touchSck = 25, touchMiso = 39, touchMosi = 32;
  int8_t sdCs = 5, sdSck = 18, sdMiso = 19, sdMosi = 23;
  int8_t gpsRx = 35, gpsTx = -1;
  int8_t nrfCe = -1, nrfCsn = -1, ccCs = -1;
#else
  int8_t spiSck = D8;       // GPIO8
  int8_t spiMiso = D9;      // GPIO9
  int8_t spiMosi = D10;     // GPIO10
#if defined(FIGLICIOUS_LITTLE_PIG)
  int8_t tftCs = -1, tftDc = -1, tftReset = -1, tftBacklight = -1;
  int8_t touchCs = -1, touchIrq = -1;
#else
  int8_t tftCs = D2;        // GPIO25 (strap input at reset; TFT CS is high impedance)
  int8_t tftDc = D3;        // GPIO7 (strap input at reset; TFT DC is high impedance)
  int8_t tftReset = -1;     // display RESET is tied high to 3V3
  int8_t tftBacklight = -1; // display board handles backlight
  int8_t touchCs = D6;      // GPIO11
  int8_t touchIrq = -1;     // touch is polled; no XIAO pin allocated
#endif
  int8_t touchSck = -1, touchMiso = -1, touchMosi = -1; // shares TFT SPI
  int8_t sdCs = D4;         // GPIO23
  int8_t sdSck = D8, sdMiso = D9, sdMosi = D10; // shared SPI
  int8_t gpsRx = D7;        // GPIO12; GPS TX -> XIAO RX only
  int8_t gpsTx = -1;        // GPS RX is not connected
#if defined(FIGLICIOUS_LITTLE_PIG)
  int8_t oledSda = D0, oledScl = D1;
  int8_t button = D6, buzzer = D5;
  int8_t nrfCe = -1, nrfCsn = -1, ccCs = -1;
#else
  int8_t nrfCe = D0;        // GPIO1, preserved from the wiring diagram
  int8_t nrfCsn = D1;       // GPIO0, preserved from the wiring diagram
  int8_t ccCs = D5;         // GPIO24, preserved from the wiring diagram
#endif
#endif
};

