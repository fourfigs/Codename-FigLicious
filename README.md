PIG-licious Neon Swine Wardriver
I am building PIG-licious for the Seeed Studio XIAO ESP32-C5 in two hardware editions: Big Pig, the full-color touchscreen wardriver, and Little Pig, the compact OLED wardriver with a multifunction button. Both editions are intended to share the same passive observation, GPS, SD logging and browser-dashboard core while using hardware-specific local interfaces.

The firmware uses only observations reported by connected hardware. A missing GPS fix, SD card, or radio receiver is shown as unavailable instead of being replaced with sample data.
Hardware editions
Component	Big Pig	Little Pig
Controller	Seeed Studio XIAO ESP32-C5	Seeed Studio XIAO ESP32-C5
Onboard radio	Dual-band 2.4/5 GHz Wi-Fi and BLE	Dual-band 2.4/5 GHz Wi-Fi and BLE
Display	480×320 ST7796S SPI TFT	Approx. 0.96-inch 128×64 I²C OLED (controller to be confirmed)
Local input	XPT2046 resistive touch	One momentary multifunction button
Storage	SPI full-size SD slot on the display assembly	Separate six-pin SPI SD module
GPS	ATGM336H, receive-only UART	ATGM336H, receive-only UART
Audio	Proposed two-pin passive piezo buzzer	Proposed two-pin passive piezo buzzer
Browser dashboard	Existing implementation	Shared dashboard intended
Firmware status	Existing 0.1.0-beta.2 source builds; hardware unverified	Proposed hardware profile; firmware build and hardware unverified


Big Pig and Little Pig are hardware editions, not independent semantic version numbers. I keep the same core firmware version in VERSION. I do not reserve GPIOs for external radios; neither edition currently requires an NRF24, CC1101 or other external transceiver. No modified SDK libraries are required.

The following descriptions of implemented firmware features refer to the existing Big Pig source unless explicitly identified as Little Pig plans.

The existing Big Pig on-device UI is implemented in src/ui.cpp. Its cyberpunk pig theme uses a code-drawn mascot, dark purple panels, pink/cyan accents and neon control borders. No external artwork is required. Preview images under docs/ui/pig-*.png use clearly synthetic fixture data. I regenerate those visual previews with bash scripts/preview_ui.sh; that script does not initialize radios or run firmware tests.

PIG-licious adds a local browser dashboard over an existing trusted Wi-Fi connection, with live scan state, selectable AP/client/BLE radar, capture counters and local sighting history. The PIGotchi companion is available from the web tab or by tapping the pig on the Big Pig native screen. Little Pig is intended to expose a compact PIGotchi status page through its OLED and button. Repeated sightings produce review cues with explicit limits; they do not establish that a device is tracking me. See [web UI, PIGotchi and guard details](docs/piglicious-web.md) for connection/setup, persistence, resource limits and hidden-SSID evidence.

[Tattle Tale](docs/tattle-tale.md) adds passive hidden-SSID evidence, manual-reboot/client-reconnection observation windows, per-AP client names and last-observed IPs, and advertised TSF-derived age. Hidden names remain bold and badged in the web UI after recovery. Findings include packet references and observed outcomes; missing traffic is not reported as proof of failure. Reboots remain manual.
Radio-use confirmation
The radio interface is designed for lab use only. Before I start a radio scan, I must check the box and press Confirm:
I confirm I will use this device only in a lab or on systems I am authorized to assess. This firmware performs receive-only scans.

The confirmation is saved on the device. Scanning stays locked until confirmed. This beta uses passive discovery, received-packet capture, and manual reboot/client reconnection observation. It has no deauthentication transmission or PMKID-provocation actions and links the standard SDK Wi-Fi library.
Packet capture and reconnection logs
When I start scanning with an SD card mounted, the firmware also records raw received Wi-Fi frames to /capture-NNNNN.pcap and a matching /capture-NNNNN.csv index. The index includes SSID when known, AP/client/transmitter/receiver MACs, the XIAO observer MAC, GPS-derived UTC when fresh, receive uptime, GPS-fix status, the observer location, channel and RSSI. AP-location estimates are separate fields labeled strongest_signal_observer_fix, with their supporting time, RSSI and fix count. They are approximate observation-based estimates, not surveyed AP coordinates. Authentication/association events, visible PMKIDs and EAPOL-Key message hints are marked. Encrypted bytes are preserved as received.

Open a Wi-Fi contact and choose TARGET & MONITOR for passive channel monitoring, or TATTLE TALE for bounded name/recovery observation. Reboot an AP or reconnect a client manually. No observation alone proves application recovery. RESUME SCAN returns to channel discovery.

See [packet capture details](docs/packet-capture.md) for the log schema, timing, resource limits and interpretation. Captures are independent of the 100-contact UI cache. The current source builds as 0.1.0-beta.2 and passes host UI/GPS tests. Physical-device operation remains unverified; earlier release binaries predate these changes.
Big Pig headless startup
At boot, the firmware reads the ST7796S display ID. If no supported display responds, it skips touch calibration and enables the web UI automatically. Failed touch calibration also falls back to headless mode. Saved trusted Wi-Fi credentials are tried first. With no saved network, or after a 20-second connection timeout, the setup hotspot starts:
- Network: Figlicious
- Password: Figlicious-Setup (case sensitive)
- Setup address: http://192.168.4.1/
- Browser login: BigPig / Figlicious-Setup (case sensitive)
In Connection & captures, confirm lab use and save the trusted network. After joining it, open the hostname shown in the browser's connection message. USB serial at 115200 baud also prints the address. Headless mode keeps the same browser login on trusted Wi-Fi. Screen mode uses BigPig with its device-screen key on trusted Wi-Fi. The setup hotspot is for configuration; scanning requires joining trusted Wi-Fi and confirming lab use.

Automatic screen detection requires TFT SDO connected to the shared D9/GPIO9 MISO line. A display without read-back cannot be distinguished from an absent display; add -DFIGLICIOUS_FORCE_DISPLAY to PlatformIO build_flags for an existing write-only screen installation. No extra detection pin is assigned. GPS is optional. Without SD, setup and live scanning work, but captures, saved history and observation logs are unavailable. Physical headless operation remains unverified.

Little Pig will use a dedicated OLED hardware profile rather than the ST7796S display-ID and touch-calibration startup path. I intend to retain browser-based setup and lab-use confirmation, including a headless fallback if the OLED is unavailable. This Little Pig startup behavior has not been implemented or tested. The existing BigPig browser login is documented above; no separate Little Pig credentials have been established.
Hardware pinout
Both editions preserve the existing SD SPI, GPS UART and proposed buzzer assignments. The pin numbers below follow my existing XIAO ESP32-C5 design reference; no existing TFT, touch, SD or GPS signal is remapped on Big Pig. Little Pig replaces the TFT and touch hardware with an OLED and a button.
XIAO pin	GPIO	Big Pig	Little Pig
D0	1	Available	OLED SDA
D1	0	Available	OLED SCL
D2	25	TFT CS	Unused (boot-time sampled)
D3	7	TFT DC/RS	Unused (boot-time sampled)
D4	23	SD CS	SD CS
D5	24	Piezo buzzer (proposed)	Piezo buzzer (proposed)
D6	11	Touch CS	Multifunction button
D7	12	GPS UART RX	GPS UART RX
D8	8	Shared SPI SCK	SD SCK
D9	9	Shared SPI MISO	SD MISO
D10	10	Shared SPI MOSI	SD MOSI


Big Pig — TFT and touchscreen
I preserve the XIAO ESP32-C5's normal SPI pins from the pinout diagram: D8/GPIO8 SCK, D9/GPIO9 MISO, and D10/GPIO10 MOSI. The display, touch controller, and SD card share those SPI signals and each uses a separate chip-select line.
Connection	XIAO ESP32-C5	Module pin	Notes
SPI clock	D8 / GPIO8	TFT SCK, touch T_CLK, SD SCK	Shared SPI clock
SPI controller input	D9 / GPIO9	Touch T_DO, SD MISO; TFT SDO for automatic detection	TFT SDO supplies the display ID. With SDO disconnected, use FIGLICIOUS_FORCE_DISPLAY for screen mode.
SPI controller output	D10 / GPIO10	TFT SDI, touch T_DIN, SD MOSI	Shared MOSI
TFT chip select	D2 / GPIO25	TFT CS	Dedicated display select
TFT data/command	D3 / GPIO7	TFT DC/RS	Dedicated display control
Touch chip select	D6 / GPIO11	Touch T_CS	XPT2046 select; touch IRQ is left unconnected and polled
SD chip select	D4 / GPIO23	SD_CS	Dedicated SD select; use the display board's SD_CS pad if using its onboard socket
GPS receive	D7 / GPIO12 (RX)	GPS TX	GPS TX is the only GPS data wire connected; leave GPS RX unconnected
Buzzer output (proposed)	D5 / GPIO24	Piezo + through 1 kΩ	Piezo − to GND; see shared buzzer notes below
Ground	GND	GND	Common ground
Module power	3V3 or 5V per the board selector	VCC	Follow the display board's J1 voltage-selector marking before applying power


D0/GPIO1 and D1/GPIO0 are available. The previous external-radio reservations are retired; D5/GPIO24 is allocated to the proposed buzzer. No vibration motor is assigned. Audible feedback remains pending buzzer identification, firmware implementation and hardware testing.

I check the display breakout's silkscreen and J1 setting before connecting power. The available photos identify the board family and its 480×320 SPI interface, but do not clearly establish the jumper setting or every connector label. I leave TFT reset disconnected from the XIAO and hold the display reset line inactive as documented for the breakout; I do not connect a signal to a pin whose function is unclear. I confirm the breakout's exact pin labels against its own silkscreen before powering it.

The assignments use the GPIOs shown in my XIAO C5 design reference and do not use the GPIO26/27/28 boot-mode strap group. GPIO25 and GPIO7 are also boot-time sampled pins on the C5 family; the display's CS/DC inputs must not drive them to an unintended level during reset. I verify the breakout input bias and startup behavior before treating boot reliability as hardware-tested.

The display pin table identifies SDO/MISO as LCD read data and is needed for automatic display detection. (LCDWiki 4.0-inch ST7796 module pin table)
Little Pig — OLED and multifunction button
Little Pig replaces the SPI TFT and XPT2046 touchscreen with a four-pin I²C OLED and a momentary button. The SD card uses its own six-pin SPI breakout. I keep D2/GPIO25 and D3/GPIO7 unused to avoid introducing loads on those boot-time sampled pins.
OLED display
OLED pin	XIAO ESP32-C5	Notes
VCC	3V3	Use a 3.3 V-compatible module
GND	GND	Common ground
SDA	D0 / GPIO1	I²C data
SCL	D1 / GPIO0	I²C clock


The intended OLED is approximately 0.96 inches, 128×64 pixels, with an SSD1306 controller and I²C address 0x3C as initial assumptions. I will confirm the actual controller, resolution, address and pull-ups before choosing the final driver configuration. SH1106 is another possible controller; it requires the corresponding display driver. U8g2 is the proposed graphics library. The I²C bus must be explicitly configured for GPIO1 SDA and GPIO0 SCL; the initial clock is 100 kHz.
Six-pin SPI SD module
SD module pin	XIAO ESP32-C5
CS	D4 / GPIO23
SCK / CLK	D8 / GPIO8
MISO / DO	D9 / GPIO9
MOSI / DI	D10 / GPIO10
VCC	Per module rating
GND	GND


I confirm the breakout's regulator and level-shifting circuit before applying power. The ESP32-C5 signal levels must remain 3.3 V-compatible, regardless of the breakout's supply voltage.
Multifunction button
Button terminal	XIAO ESP32-C5
Signal	D6 / GPIO11
Ground	GND


The button uses INPUT_PULLUP with an active-low pressed state. For a four-leg tactile switch, I use contacts on opposite electrical sides of the switch. The planned firmware uses debouncing and mutually exclusive press events so a long press does not also trigger a short-press action.
Gesture	Proposed action
Short press	Cycle OLED pages
Double press	Toggle buzzer mute
Long press (approximately 1 second)	Start or pause authorized scanning after lab-use confirmation
Extended press (approximately 3 seconds)	Open settings


Planned OLED pages include PIGotchi and system status, 2.4 GHz Wi-Fi, 5 GHz Wi-Fi, BLE, GPS and satellite status, and SD/capture status. These are proposed interface features, not claims of implemented functionality.
Shared GPS and buzzer wiring
Component pin	XIAO ESP32-C5	Notes
GPS TX	D7 / GPIO12	UART RX; initial baud rate 9600
GPS RX	Disconnected	Receive-only GPS wiring
GPS VCC	Per breakout rating	Confirm voltage and 3.3 V UART levels
GPS GND	GND	Common ground
Piezo +	D5 / GPIO24 through 1 kΩ	Proposed PWM output
Piezo −	GND	Common ground


The buzzer connection assumes a small two-pin, 3.3 V-compatible passive piezo element. I will confirm its type and electrical rating before connecting it directly to the GPIO. If it is an electromagnetic or higher-current buzzer, I will use a suitable driver circuit instead. The intended firmware uses PWM for startup sounds, UI feedback and configurable alerts. No external radio or vibration motor GPIO is reserved.
Firmware build
Big Pig — existing build target
I build the existing C5 firmware with PlatformIO:
pio run -e wardriver
The resulting application image is .pio/build/wardriver/firmware.bin. To flash from PlatformIO when the XIAO is connected:
pio run -e wardriver -t upload
I do not call an image flashable until the build completes successfully. I have not tested this firmware on connected hardware. The existing wardriver target predates the proposed buzzer assignment; it is not evidence that buzzer support has been implemented.
Little Pig — planned build target
I intend to add a separate PlatformIO hardware profile (proposed name: little-pig) for the OLED, button and buzzer. It will share the core firmware and use a hardware-specific display and input layer. I will retain wardriver for Big Pig to avoid breaking the existing build workflow. The Little Pig environment name is a proposal; it has not been added to platformio.ini or compiled. No Little Pig binary is claimed to exist.
SDK and library policy
Both hardware editions use stock Espressif SDK libraries, including the original libnet80211.a for the selected chip and framework version. I use official, unmodified framework packages and project-local application code. The previously supplied modified archive is not required or linked. No global SDK archive should be overwritten, and modified archives are not part of the release package.
Versioned beta builds
The single version source is VERSION (initial beta 0.1.0-beta.1; current documented source 0.1.0-beta.2). Run pio run -e wardriver for the existing Big Pig target. Successful builds package versioned individual BIN files, a merged image, SHA-256 checksums, flash offsets, and a source fingerprint in builds/XiaoC5/<version>/. See [beta build notes](docs/beta-builds.md).

Once both profiles are implemented, I intend to distinguish hardware editions in the package path and binary filenames to prevent flashing the wrong configuration. Proposed layout:
builds/XiaoC5/<version>/
├── BigPig/
│   └── PIG-licious-BigPig-XIAO-ESP32-C5-<version>-full.bin
└── LittlePig/
    └── PIG-licious-LittlePig-XIAO-ESP32-C5-<version>-full.bin
Each edition will retain its own individual images, checksums, offsets and source fingerprint. This layout is proposed; the existing packaging scripts have not been changed. Hardware-specific builds use the same SemVer version for the corresponding source release.
Next steps
- Confirm the OLED controller, I²C address, SD breakout voltage requirements and passive piezo rating.
- Add the Little Pig hardware profile and compact OLED/button interface.
- Implement and validate shared buzzer support on both editions.
- Build and test each edition independently, including startup, GPS, SD, UI and browser fallback.
- Update packaging to identify each hardware edition and preserve build provenance.
- Add reconnect tests.
- Add active PMKID/handshake testing.
- Add a combined handshake and reconnect test.
These are planned features, not capabilities of the current passive beta. The existing active-test roadmap items remain deferred and are outside the current stock-SDK, receive-only hardware-edition work.