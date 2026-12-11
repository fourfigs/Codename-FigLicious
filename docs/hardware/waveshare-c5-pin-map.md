# Waveshare ESP32-C5 Peripheral Map

This map targets the Waveshare ESP32-C5-WIFI6-KIT. Its core routing follows the
proven Project Pancake C5 layout, reviewed at revision
`02528ded8feb242a8400e575b14e489ada1f960b`. FigLicious retains its ST7796S
display and resistive SPI touch drivers instead of Pancake's display stack.

## Shared SPI2 bus

| Signal | C5 GPIO | Consumers |
| --- | ---: | --- |
| SCK | 23 | TFT, touch, microSD, E01-ML01DP5 |
| MOSI | 24 | TFT, touch, microSD, E01-ML01DP5 |
| MISO | 4 | TFT, touch, microSD, E01-ML01DP5 |

Every device has a separate chip-select line. Firmware must leave all selects
high until initialization and serialize transactions through one SPI bus manager.

## Display, touch, and storage

| Function | C5 GPIO | Notes |
| --- | ---: | --- |
| TFT chip select | 5 | ST7796S `CS` |
| TFT data/command | 3 | ST7796S `DC/RS` |
| TFT reset | 2 | Boot-strapping pin; validate as described below |
| TFT backlight control | 26 | PWM to a transistor/driver, never directly to the LED load |
| Touch chip select | 8 | Resistive touch controller `T_CS` |
| Touch interrupt | Not connected initially | Polling avoids consuming strap GPIO25 |
| microSD chip select | 7 | Boot-strapping pin; validate as described below |

Screen-module wiring:

- `T_CLK`, `SCK`, and `SD_SCK` -> GPIO23
- `T_DIN`, `SDI(MOSI)`, and `SD_MOSI` -> GPIO24
- `T_DO`, `SDO(MISO)`, and `SD_MISO` -> GPIO4
- `T_CS` -> GPIO8
- TFT `CS` -> GPIO5
- TFT `DC/RS` -> GPIO3
- TFT `RESET` -> GPIO2
- `SD_CS` -> GPIO7

Keep the display configured for the ST7796S at 480x320. Do not substitute
Pancake's ILI9341 configuration or FT6336 capacitive-touch driver.

## E01-ML01DP5

| Function | C5 GPIO | Notes |
| --- | ---: | --- |
| CSN | 0 | Dedicated SPI chip select |
| CE | 1 | Radio enable |
| IRQ | Not connected initially | Add later only if polling is inadequate |

Power the E01 from the dedicated 3.3 V radio rail with local bulk and ceramic
decoupling. It must not be powered from a GPIO.

## GPS and S3 controller link

| Function | C5 GPIO | Direction at C5 |
| --- | ---: | --- |
| GPS TX | 13 | Output to GPS RX |
| GPS RX | 14 | Input from GPS TX |
| Controller UART RX | 9 | Input from S3 D6/GPIO43 TX |
| Controller UART TX | 10 | Output to S3 D7/GPIO44 RX |

Connect a common ground between the C5, S3, GPS, and all peripherals. All UART
logic is 3.3 V.

## Board-reserved and available functions

| GPIO | Use |
| ---: | --- |
| 6 | Battery-voltage ADC input, if fitted |
| 11, 12 | Console/debug UART |
| 27 | Onboard addressable RGB LED; also a strap pin |
| 25 | Leave free initially; strap pin and possible future touch IRQ |
| 28 | Keep clear for reliable boot unless hardware validation proves safe |

## Boot-safety requirements

GPIO2, GPIO7, GPIO25, GPIO27, and GPIO28 have boot-strapping roles on the
ESP32-C5. External devices must not force invalid levels during reset.

1. TFT reset on GPIO2 must be electrically passive during C5 reset.
2. The SD card's GPIO7 chip select must remain deasserted during boot.
3. Firmware must explicitly reset and configure reused GPIOs before peripheral
   initialization.
4. Validate cold boot, reset-button boot, and power cycling with every peripheral
   installed before freezing the PCB or harness.

See [C5 driver contract](c5-driver-contract.md) for ownership and bus sharing.
