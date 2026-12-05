# Waveshare ESP32-C5 peripheral assignments

This map applies to the Waveshare ESP32-C5-WIFI6-KIT based on the
ESP32-C5-WROOM-1 series module.

## Shared SPI2 bus

The ESP32-C5 exposes one general-purpose hardware SPI controller. The TFT,
touch controller, SD card, and E01-ML01DP5 share its clock and data signals.

| Signal | GPIO |
| --- | ---: |
| SCK | 9 |
| MOSI | 10 |
| MISO | 8 |

Each device is registered separately with its required clock rate and SPI
transaction settings. Exactly one chip-select may be active at a time.

## ST7796S TFT, touch, and SD

| Module signal | GPIO / connection |
| --- | --- |
| TFT SCK | GPIO9 |
| TFT SDI / MOSI | GPIO10 |
| TFT SDO / MISO | GPIO8 |
| TFT CS | GPIO3 |
| TFT DC/RS | GPIO4 |
| TFT RESET | GPIO5 |
| TFT VCC | Module-rated supply; confirm before connection |
| TFT LED | Dedicated backlight supply or driver, never a GPIO power source |
| Touch T_CLK | GPIO9 |
| Touch T_DIN | GPIO10 |
| Touch T_DO | GPIO8 |
| Touch T_CS | GPIO13 |
| Touch T_IRQ | Not connected; firmware polls touch state |
| SD_SCK | GPIO9 |
| SD_MOSI | GPIO10 |
| SD_MISO | GPIO8 |
| SD_CS | GPIO23 |

The SD header's silkscreen labels, rather than physical left-to-right position,
are authoritative during assembly.

## E01-ML01DP5

| E01 signal | GPIO / connection |
| --- | --- |
| VCC | Dedicated regulated 3.3 V radio rail |
| GND | Common ground |
| SCK | GPIO9 |
| MOSI | GPIO10 |
| MISO | GPIO8 |
| CSN | GPIO0 |
| CE | GPIO1 |
| IRQ | Not connected in the initial build |

Place 100 nF ceramic and 47–100 µF low-ESR capacitance at the module. Attach its
antenna before enabling transmission.

## GPS and S3 UART

| Function | GPIO |
| --- | ---: |
| GPS receiver input (GPS TX to C5) | 14 |
| UART RX from S3 D6/TX | 24 |
| UART TX to S3 D7/RX | 26 |

The first GPS implementation is receive-only. The GPS receiver's supply voltage
and exact model remain an assembly-time verification item.

## Reserved or avoided pins

- GPIO6 is connected to the Waveshare battery-voltage circuit.
- GPIO15 is identified by Waveshare as occupied on applicable board variants.
- GPIO27 drives the onboard RGB LED on current revisions.
- GPIO28 is used by BOOT.
- GPIO11 and GPIO12 remain available to the board's programming/debug UART.
- GPIO2, GPIO7, and GPIO25 are avoided because they are ESP32-C5 strapping pins.

## Initial bus validation

Bring up the TFT, touch, SD, and E01 individually. Then combine one additional
device at a time and verify that every inactive peripheral releases MISO. If a
module drives MISO while deselected, add a tri-state buffer or bus switch rather
than relying on firmware timing.
