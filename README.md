# FigLicious Neon Swine Wardriver

I am building this firmware for a Seeed XIAO ESP32-C5 with a combined 480×320 ST7796S SPI display, XPT2046 resistive touch and full size SD module, plus an ATGM336H UART GPS receiver. The firmware uses only observations reported by connected hardware. A missing GPS fix, SD card, or radio receiver is shown as unavailable instead of being replaced with sample data.

The on-device UI is implemented in `src/ui.cpp`. Its cyberpunk pig theme uses a code-drawn mascot, dark purple panels, pink/cyan accents and neon control borders. No external artwork is required. Preview images under `docs/ui/pig-*.png` use clearly synthetic fixture data. I regenerate those visual previews with `bash scripts/preview_ui.sh`; that script does not initialize radios or run firmware tests.

PIGlicious adds a local browser dashboard over an existing trusted Wi-Fi connection, with live scan state, selectable AP/client/BLE radar, capture counters and local sighting history. The PIGotchi companion is available from the web tab or by tapping the pig on the native screen. Repeated sightings produce review cues with explicit limits; they do not establish that a device is tracking me. See [web UI, PIGotchi and guard details](docs/piglicious-web.md) for connection/setup, persistence, resource limits and hidden-SSID evidence.

[Tattle Tale](docs/tattle-tale.md) adds passive hidden-SSID evidence, manual-reboot/client-reconnection observation windows, per-AP client names and last-observed IPs, and advertised TSF-derived age. Hidden names remain bold and badged in the web UI after recovery. Findings include packet references and observed outcomes; missing traffic is not reported as proof of failure. Reboots remain manual.

## Radio-use confirmation

The radio interface is designed for lab use only. Before I start a radio scan, I must check the box and press **Confirm**:

> I confirm I will use this device only in a lab or on systems I am authorized to assess. This firmware performs receive-only scans.

The confirmation is saved on the device. Scanning stays locked until confirmed. This beta uses passive discovery, received-packet capture, and manual reboot/client reconnection observation. It has no deauthentication transmission or PMKID-provocation actions and links the standard SDK Wi-Fi library.

## Packet capture and reconnection logs

When I start scanning with an SD card mounted, the firmware also records raw received Wi-Fi frames to `/capture-NNNNN.pcap` and a matching `/capture-NNNNN.csv` index. The index includes SSID when known, AP/client/transmitter/receiver MACs, the XIAO observer MAC, GPS-derived UTC when fresh, receive uptime, GPS-fix status, the observer location, channel and RSSI. AP-location estimates are separate fields labeled `strongest_signal_observer_fix`, with their supporting time, RSSI and fix count. They are approximate observation-based estimates, not surveyed AP coordinates. Authentication/association events, visible PMKIDs and EAPOL-Key message hints are marked. Encrypted bytes are preserved as received.

Open a Wi-Fi contact and choose **TARGET & MONITOR** for passive channel monitoring, or **TATTLE TALE** for bounded name/recovery observation. Reboot an AP or reconnect a client manually. No observation alone proves application recovery. **RESUME SCAN** returns to channel discovery.


See [packet capture details](docs/packet-capture.md) for the log schema, timing, resource limits and interpretation. Captures are independent of the 100-contact UI cache. These source changes have not been built or tested; the existing release binary predates them.

## Hardware pinout

I preserve the XIAO ESP32-C5's normal SPI pins from the pinout diagram: D8/GPIO8 SCK, D9/GPIO9 MISO, and D10/GPIO10 MOSI. The display, touch controller, and SD card share those SPI signals and each uses a separate chip-select line.

| Connection | XIAO ESP32-C5 | Module pin | Notes |
| --- | --- | --- | --- |
| SPI clock | D8 / GPIO8 | TFT SCK, touch T_CLK, SD SCK | Shared SPI clock |
| SPI controller input | D9 / GPIO9 | Touch T_DO, SD MISO; optional TFT SDO | The display SDO is for reading from the LCD. This firmware only writes pixels, so I can leave TFT SDO disconnected. If I add LCD read-back later, I connect TFT SDO to this same D9 MISO line. |
| SPI controller output | D10 / GPIO10 | TFT SDI, touch T_DIN, SD MOSI | Shared MOSI |
| TFT chip select | D2 / GPIO25 | TFT CS | Dedicated display select |
| TFT data/command | D3 / GPIO7 | TFT DC/RS | Dedicated display control |
| Touch chip select | D6 / GPIO11 | Touch T_CS | XPT2046 select; touch IRQ is left unconnected and polled |
| SD chip select | D4 / GPIO23 | SD_CS | Dedicated SD select; use the display board's SD_CS pad if using its onboard socket |
| GPS receive | D7 / GPIO12 (RX) | GPS TX | GPS TX is the only GPS data wire connected; leave GPS RX unconnected |
| Ground | GND | GND | Common ground |
| Module power | 3V3 or 5V per the board selector | VCC | Follow the display board's J1 voltage-selector marking before applying power |

The XIAO pinout image also assigns D0/GPIO1 to Ebyte CE, D1/GPIO0 to Ebyte CSN, and D5/GPIO24 to CC-CS; those assignments are preserved. I have not assigned an actuator pin. Beep and vibration choices remain unavailable until I identify the connected hardware and its wiring.

I check the display breakout's silkscreen and J1 setting before connecting power. The available photos identify the board family and its 480×320 SPI interface, but do not clearly establish the jumper setting or every connector label. I leave TFT reset disconnected from the XIAO and hold the display reset line inactive as documented for the breakout; I do not connect a signal to a pin whose function is unclear. I confirm the breakout's exact pin labels against its own silkscreen before powering it.

The assignments use the GPIOs shown in my XIAO C5 design reference and do not use the GPIO26/27/28 boot-mode strap group. GPIO25 and GPIO7 are also boot-time sampled pins on the C5 family; the display's CS/DC inputs must not drive them to an unintended level during reset. I verify the breakout input bias and startup behavior before treating boot reliability as hardware-tested.

The display pin table identifies SDO/MISO as LCD read data and says it can be omitted when read-back is not needed. ([LCDWiki 4.0-inch ST7796 module pin table](https://www.lcdwiki.com/4.0inch_SPI_Module_ST7796))

## Firmware build

I build the C5 firmware with PlatformIO:

```sh
pio run -e wardriver
```

The resulting application image is `.pio/build/wardriver/firmware.bin`. To flash from PlatformIO when the XIAO is connected:

```sh
pio run -e wardriver -t upload
```

I do not call an image flashable until the build completes successfully. I have not tested this firmware on connected hardware.

## `libnet80211.a` status

The supplied archive remains in `updated-lib/libnet80211.a` locally. This passive beta links the standard SDK library; the patched archive and earlier release image are excluded from the beta commit and package. No global SDK archive is overwritten.

## Versioned beta builds

The single version source is `VERSION` (initial beta `0.1.0-beta.1`). Run `pio run -e wardriver`. Successful builds package versioned individual BIN files, a merged image, SHA-256 checksums, flash offsets, and a source fingerprint in `builds/XiaoC5/<version>/`. See [beta build notes](docs/beta-builds.md).

## Next steps

- Add reconnect tests.
- Add active PMKID/handshake testing.
- Add a combined handshake and reconnect test.

These are planned features, not capabilities of the current passive beta.
