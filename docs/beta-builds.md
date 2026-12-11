# XIAO C5 beta packages

`VERSION` is the single version source. Use `MAJOR.MINOR.PATCH-beta.N`, beginning with `0.1.0-beta.1`. Increase the beta number whenever build sources change after a successful package. The build refuses a lower packaged version or changed source content under an existing version. It also refuses to replace an existing package with different binaries or tool versions.

Run `pio run -e wardriver -e onefig -e cyd28 -e nm-c5-cyd` from the project root. The version appears at startup, on the display loading screen, in `/api/state`, and in the web footer. The build generates `include/version.h`; do not edit it directly.

Successful builds create separate versioned packages under `builds/XiaoC5/`, `builds/CYD28/`, and `builds/NM-CYD-C5/` with component BINs, a merged BIN, and the matching diagnostic ELF. The manifest records SHA-256 checksums, source fingerprint, package versions, flash offsets, and the build profile. The merge places each original component at its builder-supplied offset with erased-flash padding and verifies every component byte. Flash the merged image at `0x0`, or the separate components at the offsets in `FLASHING.txt`. No device is flashed automatically.

The 4 Fig audit beta includes passive discovery, received-packet logging, a channel-wide passive reconnect watch, and bounded AP/client reconnect actions from the native target monitor. It links the installed framework Wi-Fi library and records that archive's checksum in the package manifest. The project-local `updated-lib/libnet80211.a` currently fails the linker archive format check. Earlier `release/` binaries are not this beta.

A successful compile and merge do not verify display wiring, touch, SD, GPS, radio behavior, or recovery on physical hardware.

`onefig` builds the compact XIAO ESP32-C5 OLED/button profile. For 2.8 Newtons,
`cyd28` targets the user's ESP32-2432S028 with Micro USB and USB C, assuming an
ST7789 panel. `cyd28-2usb` is an alias. If the panel is marked ILI9341, use
`cyd28-ili9341`. `nm-c5-cyd` targets the separate NM-CYD-C5 board with its own
SPI and GPIO mapping, ST7789 panel, 16 MB flash and 8 MB PSRAM.

Run `pio run -e cyd28 -e nm-c5-cyd` to build the two 2.8 Newtons targets.
The 320×240 displays use native-resolution small text to preserve glyph strokes.
The two-USB CYD bounds each Bluetooth scan to 32 distinct devices to limit heap
use; additional advertisements are reported as omitted over USB serial.
GPS is detected from
received NMEA and remains optional. Without a GPS receiver the device keeps
running and records observations without location. An absent SD card also leaves
scanning available, while PCAP, logs and exports require SD. Neither board has
been tested on physical hardware.
