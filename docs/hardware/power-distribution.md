# Power distribution and bring-up

## Rails

The system uses one regulated 5 V source with at least 4 A of available current
and a star distribution topology.

| Branch | Supply | Notes |
| --- | --- | --- |
| XIAO ESP32-S3 + Wio-SX1262 | 5 V at `VIN`/`5V` | The XIAO regulator produces the radio's 3.3 V rail. |
| Waveshare ESP32-C5-WIFI6-KIT | 5 V input | Do not backfeed it from a second powered USB connection. |
| ST7796S module and backlight | Module-rated input | Confirm the module's VCC and LED ratings before connection. |
| E01-ML01DP5 | Dedicated regulated 3.3 V | Never connect to 5 V. |
| CC1101 module | Dedicated regulated 3.3 V | Never connect to 5 V. |
| GPS | Module-rated input | The exact receiver model remains to be recorded. |

The external 3.3 V regulator should be rated for at least 1 A. Its output powers
only the external E01 and CC1101 modules; it must not be tied to either
development board's regulated 3.3 V output. All grounds are common.

## Local decoupling

- Place 100 nF ceramic and 47–100 µF low-ESR capacitance beside each external
  radio.
- Place 470–1000 µF across 5 V and ground near the TFT/C5 load cluster.
- Route the 5 V trunk and ground with conductors sized for the complete load,
  rather than passing display or radio current through a development board.

## USB rule

Use only one source for the shared 5 V rail. When external power is active,
program through a data-only USB connection or otherwise isolate USB VBUS. Do
not connect ordinary powered USB cables to multiple boards on the shared rail.

## Bring-up sequence

1. Verify the unloaded 5 V and external 3.3 V rails with a meter.
2. Power each controller alone and confirm its regulated rail.
3. Add the TFT with its backlight disabled, then enable the backlight.
4. Add the SD card and GPS.
5. Add one external radio at a time with its antenna fitted.
6. Measure idle and peak current after every addition.
7. Enable only one transmitter at a time until the scheduler and power behavior
   have been validated.

## Firmware power policy

The S3 is responsible for coordinating transmit permission. Wi-Fi, SX1262,
E01-ML01DP5, and CC1101 high-power transmissions should not begin
simultaneously. Brownout or controller-reset events must be logged and treated
as a failed power-budget test.
