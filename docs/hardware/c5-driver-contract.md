# C5 Display, Touch, and SPI Driver Contract

The C5 owns the user interface, microSD storage, and E01-ML01DP5. All four
devices share SPI2 and therefore use one coordinated bus.

## SPI bus manager

The bus manager owns GPIO23 SCK, GPIO24 MOSI, and GPIO4 MISO. It must:

- register each peripheral separately with its own clock and select settings;
- keep every chip select high before device initialization;
- serialize transactions and protect multi-step operations with a mutex;
- permit display DMA without interruption by touch, storage, or radio traffic;
- reset reused GPIOs before assigning peripheral functions.

## ST7796S display driver

The display remains an ST7796S driver for the 480x320 TFT. It owns GPIO5 CS,
GPIO3 DC/RS, GPIO2 reset, and GPIO26 backlight control.

- Execute an ST7796S-specific reset and initialization sequence.
- Expose RGB565 frame-region writes for the dashboard renderer.
- Use bounded transfer buffers; PSRAM is optional rather than required to boot.
- Leave the backlight off until initialization succeeds.

Do not use an ILI9341 initialization table merely because the reference project
does. The controllers are not register-compatible substitutes.

## Resistive touch driver

The touch driver targets the module's SPI resistive controller
(XPT2046/HR2046-compatible unless inspection proves otherwise). It shares the
SPI pins and owns GPIO8 `T_CS`.

- Poll for touch rather than depending on `T_IRQ` initially.
- Filter raw X, Y, and pressure samples.
- Apply orientation-aware calibration before publishing screen coordinates.
- Store calibration values in NVS.
- Release the SPI bus between polling cycles.

Do not enable Pancake's FT6336 I2C capacitive-touch driver. `T_IRQ` can be
assigned later after the controller and boot behavior are verified.

## microSD and E01 drivers

The microSD device owns GPIO7 CS. It must be deasserted during boot and mounted
only after the shared bus exists. File work should occur outside display-critical
sections where practical.

The E01 owns GPIO0 CSN and GPIO1 CE. Configure its supported SPI rate separately
from the display rate. Begin with IRQ disconnected and a polling state machine.

## Initialization order

1. Establish safe GPIO levels with all chip selects high and backlight off.
2. Initialize SPI2 and its synchronization primitive.
3. Initialize the ST7796S and render a minimal boot dashboard.
4. Initialize and calibrate resistive touch.
5. Mount microSD.
6. Initialize the E01 in a non-transmitting idle state.
7. Start optional background workers after the dashboard is responsive.

Report failures independently so a missing SD card or radio cannot prevent the
dashboard from booting.
