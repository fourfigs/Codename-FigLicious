# XIAO ESP32-S3 radio assignments

This map applies to the regular Seeed Studio XIAO ESP32-S3 with the
Wio-SX1262 rider shown in the hardware reference photographs.

## Rider assignments

| XIAO pin | GPIO | Wio-SX1262 function |
| --- | ---: | --- |
| D0 | 1 | DIO1 |
| D1 | 2 | BUSY |
| D2 | 3 | RESET |
| D3 | 4 | NSS / chip select |
| D4 | 5 | RF switch |
| D8 | 7 | SPI SCK |
| D9 | 8 | SPI MISO |
| D10 | 9 | SPI MOSI |

The rider passes D5, D6, and D7 through for application use.

## Application assignments

| XIAO pin | GPIO | Function |
| --- | ---: | --- |
| D5 | 6 | CC1101 chip select |
| D6 | 43 | UART TX to the C5 |
| D7 | 44 | UART RX from the C5 |

## CC1101 connection

The CC1101 shares the rider's SPI clock and data lines.

| CC1101 | S3/rider connection |
| --- | --- |
| VCC | Dedicated regulated 3.3 V radio rail |
| GND | Common ground |
| SCK | D8 / rider SCK |
| MISO | D9 / rider MISO |
| MOSI | D10 / rider MOSI |
| CSN | D5 / GPIO6 |
| GDO0 | Not connected in the initial build |
| GDO2 | Not connected in the initial build |

Firmware polls CC1101 status in the initial build. An interrupt assignment may
be added only after another S3 GPIO is deliberately made available.

## Radio coordination

The SX1262 and CC1101 must never be selected on SPI simultaneously. Firmware
also prevents simultaneous transmission and keeps the inactive radio in
standby. Fit the frequency-correct antenna before enabling either transmitter,
and record the CC1101 module's actual frequency variant before implementing its
radio profile.
