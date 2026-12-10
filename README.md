PIG-licious Neon Swine Wardriver
PIG-licious supports two Seeed Studio XIAO ESP32-C5 hardware editions: Big Pig, the full-color touchscreen wardriver, and Little Pig, the compact OLED wardriver with a multifunction button. Both share active Wi-Fi/BLE discovery, received-frame observation, GPS, SD logging, PIGotchi and the browser dashboard while using hardware-specific local interfaces.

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
Browser dashboard	Shared implementation	Shared implementation
Firmware status	0.1.0-beta.3 builds; hardware unverified	0.1.0-beta.3 builds; hardware unverified


Big Pig and Little Pig are hardware editions, not independent semantic version numbers. They share the version in `VERSION` and common firmware services. Hardware-specific configuration selects the local display/input layer and device identity. Both builds link the project-owned `updated-lib/libnet80211.a` without overwriting PlatformIO's installed files.

The following descriptions apply to both editions unless explicitly identified otherwise.

The existing Big Pig on-device UI is implemented in src/ui.cpp. Its cyberpunk pig theme uses a code-drawn mascot, dark purple panels, pink/cyan accents and neon control borders. No external artwork is required. Preview images under docs/ui/pig-*.png use clearly synthetic fixture data. I regenerate those visual previews with bash scripts/preview_ui.sh; that script does not initialize radios or run firmware tests.

PIG-licious adds a local browser dashboard over an existing trusted Wi-Fi connection, with live scan state, selectable AP/client/BLE radar, capture counters and local sighting history. PIGotchi is available from the web tab, the Big Pig screen and the Little Pig OLED. Repeated sightings produce review cues with explicit limits; they do not establish that a device is tracking me. See [web UI, PIGotchi and guard details](docs/piglicious-web.md) for connection/setup, persistence, resource limits and hidden-SSID evidence.

[Tattle Tale](docs/tattle-tale.md) adds hidden-SSID evidence, manual-reboot/client-reconnection observation windows, per-AP client names and last-observed IPs, and advertised TSF-derived age. Hidden names remain bold and badged in the web UI after recovery. Findings include packet references and observed outcomes; missing traffic is not reported as proof of failure. Reboots remain manual.
Radio-use confirmation
The radio interface is designed for lab use only. Before any scan or active association attempt starts after a fresh edition install, I must check the box and press Confirm:
I confirm I will use this device only in a lab or on systems I am authorized to assess.

The confirmation is saved in an edition-specific preferences namespace. Scanning stays locked until confirmed. Discovery uses active Wi-Fi probes (including hidden results), active BLE scan requests and received management-frame evidence. Selected visible WPA-family lab APs also offer bounded PMKID and handshake association attempts using an intentionally invalid test key. These attempts require writable SD capture, send no deauthentication frames, stop automatically and log only what was observed.
Packet capture and reconnection logs
When I start scanning with an SD card mounted, the firmware also records raw received Wi-Fi frames to /capture-NNNNN.pcap and a matching /capture-NNNNN.csv index. The index includes SSID when known, AP/client/transmitter/receiver MACs, the XIAO observer MAC, GPS-derived UTC when fresh, receive uptime, GPS-fix status, the observer location, channel and RSSI. AP-location estimates are separate fields labeled strongest_signal_observer_fix, with their supporting time, RSSI and fix count. They are approximate observation-based estimates, not surveyed AP coordinates. Authentication/association events, visible PMKIDs and EAPOL-Key message hints are marked. Encrypted bytes are preserved as received.

Open a Wi-Fi contact and choose TARGET & MONITOR for passive channel monitoring, or TATTLE TALE for bounded name/recovery observation. Reboot an AP or reconnect a client manually. No observation alone proves application recovery. RESUME SCAN returns to channel discovery.

See [packet capture details](docs/packet-capture.md) for the log schema, timing, resource limits and interpretation. Captures are independent of the 100-contact UI cache. Both `0.1.0-beta.3` targets build and the host UI/GPS/Little Pig tests pass. Physical-device operation remains unverified.
Big Pig headless startup
At boot, the firmware reads the ST7796S display ID. If no supported display responds, it skips touch calibration and enables the web UI automatically. Failed touch calibration also falls back to headless mode. Saved trusted Wi-Fi credentials are tried first. With no saved network, or after a 20-second connection timeout, the setup hotspot starts:
- Network: Figlicious
- Password: Figlicious-Setup (case sensitive)
- Setup address: http://192.168.4.1/
- Browser login: BigPig / Figlicious-Setup (case sensitive)
In Connection & captures, confirm lab use and save the trusted network. After joining it, open the hostname shown in the browser's connection message. USB serial at 115200 baud also prints the address. Headless mode keeps the same browser login on trusted Wi-Fi. Screen mode uses BigPig with its device-screen key on trusted Wi-Fi. The setup hotspot is for configuration; scanning requires joining trusted Wi-Fi and confirming lab use.

Automatic screen detection requires TFT SDO connected to the shared D9/GPIO9 MISO line. A display without read-back cannot be distinguished from an absent display; add -DFIGLICIOUS_FORCE_DISPLAY to PlatformIO build_flags for an existing write-only screen installation. No extra detection pin is assigned. GPS is optional. Without SD, setup and live scanning work, but captures, saved history and observation logs are unavailable. Physical headless operation remains unverified.

Little Pig uses a dedicated OLED hardware profile rather than the ST7796S display-ID and touch-calibration path. SSD1306 detection is bounded; an absent OLED falls back to browser setup without blocking other initialization. Little Pig uses the `LittlePig` browser username, `LittlePig-<MAC suffix>` setup SSID, `little-pig-<MAC suffix>.local` hostname and separate preferences namespaces to avoid Big Pig credential or hostname collisions.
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


The provisional display profile is SSD1306, 128×64, I²C address `0x3C`. The native framebuffer driver explicitly configures GPIO1 SDA and GPIO0 SCL at 100 kHz and has no external display dependency. Confirm the actual controller, address and pull-ups on hardware; an SH1106 module needs a different driver.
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


The button uses INPUT_PULLUP with an active-low pressed state. For a four-leg tactile switch, use contacts on opposite electrical sides. Debounced events are mutually exclusive, so a three-second settings hold does not also toggle scanning.
Gesture	Action
Short press	Cycle OLED pages
Double press	Toggle buzzer mute
Long press (approximately 1 second)	Start or pause authorized scanning; toggle piezo enable while on Settings
Extended press (approximately 3 seconds)	Open settings


OLED pages include PIGotchi/system status, 2.4 GHz Wi-Fi, 5 GHz Wi-Fi, BLE, GPS/satellite status, SD/capture status and settings. Missing devices are labeled unavailable rather than populated with fixture data.
Shared GPS and buzzer wiring
Component pin	XIAO ESP32-C5	Notes
GPS TX	D7 / GPIO12	UART RX; initial baud rate 9600
GPS RX	Disconnected	Receive-only GPS wiring
GPS VCC	Per breakout rating	Confirm voltage and 3.3 V UART levels
GPS GND	GND	Common ground
Piezo +	D5 / GPIO24 through 1 kΩ	Proposed PWM output
Piezo −	GND	Common ground


The buzzer connection assumes a small two-pin, 3.3 V-compatible passive piezo element. Confirm its type and electrical rating before connecting it directly. If it is electromagnetic or higher-current, use a suitable driver circuit. Firmware tones are nonblocking, and enable and mute are persisted independently. No external radio or vibration motor GPIO is reserved.
Firmware build
Big Pig — existing build target
I build the existing C5 firmware with PlatformIO:
pio run -e wardriver
The resulting application image is .pio/build/wardriver/firmware.bin. To flash from PlatformIO when the XIAO is connected:
pio run -e wardriver -t upload
I do not call an image flashable until the build completes successfully. I have not tested this firmware on connected hardware. The existing wardriver target predates the proposed buzzer assignment; it is not evidence that buzzer support has been implemented.
Little Pig — build target
Build Little Pig with `pio run -e little_pig`. The application image is `.pio/build/little_pig/firmware.bin`.
Radio library policy
Both hardware editions link `updated-lib/libnet80211.a`. `scripts/use_patched_net80211.py` puts that directory first in the link search path and records the archive SHA-256 in each manifest without overwriting global files. Radio control uses the normal Arduino/Espressif Wi-Fi and BLE APIs.
Versioned beta builds
The single version source is `VERSION` (current source `0.1.0-beta.3`). Run `pio run -e wardriver -e little_pig` for both targets. Successful builds package versioned component/merged BIN files, SHA-256 checksums, offsets and source/radio archive fingerprints under `builds/XiaoC5/<version>/<edition>/`. See [beta build notes](docs/beta-builds.md).

Packaging distinguishes hardware editions in both paths and filenames:
builds/XiaoC5/<version>/
├── BigPig/
│   └── PIG-licious-BigPig-XIAO-ESP32-C5-<version>-merged.bin
└── LittlePig/
    └── PIG-licious-LittlePig-XIAO-ESP32-C5-<version>-merged.bin
Each edition retains individual images, checksums, offsets and provenance under the same SemVer.
Hardware validation still required
- Confirm the OLED controller/address/pull-ups, SD breakout voltage requirements and passive piezo electrical rating.
- Flash both editions and validate boot, discovery, GPS, SD, dashboard reconnection, display/input, piezo and missing-peripheral behavior.
- Exercise PMKID/handshake attempts only against an authorized WPA-family lab AP and inspect the PCAP/CSV evidence. A successful compile is not physical or radio validation.
