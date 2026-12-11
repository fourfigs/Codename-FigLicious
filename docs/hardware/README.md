# Hardware plan

This directory records the proposed FigLicious hardware architecture. It is a
design contract for firmware development, not an instruction to energize an
unverified assembly.

## System roles

- **Seeed Studio XIAO ESP32-S3 with Wio-SX1262 rider:** system coordinator,
  LoRa radio, CC1101 radio, and the authoritative application state.
- **Waveshare ESP32-C5-WIFI6-KIT:** dashboard rendering, touchscreen input,
  storage, GPS reception, E01-ML01DP5, Wi-Fi, and Bluetooth LE.
- **ST7796S 480×320 module:** TFT, resistive touch, and removable microSD.

The controllers communicate over a dedicated 3.3 V UART and share ground.
Peripheral pin maps, power distribution, and the message protocol are specified
in separate documents so each part can be reviewed independently.

## Design rules

1. No 5 V signal may enter a 3.3 V GPIO or radio supply pin.
2. High-current peripherals are powered from the distribution system, not from
   a GPIO.
3. SPI devices have independent chip-select lines and only one may be selected
   at a time.
4. Radio transmissions are scheduled to avoid simultaneous high-current and
   high-interference operation.
5. Unknown module variants, voltage requirements, and antenna bands remain
   explicit blockers rather than assumptions in firmware.

## Specifications

- [Power distribution and bring-up](power-distribution.md)
- [XIAO ESP32-S3 radio assignments](xiao-s3-radio-map.md)
- [Waveshare ESP32-C5 peripheral assignments](waveshare-c5-pin-map.md)
- [C5 display, touch, and SPI driver contract](c5-driver-contract.md)
- [S3-to-C5 communication contract](controller-link.md)
