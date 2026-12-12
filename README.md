# FIGlicious

**Friendlyish Information Gathering is Delicious.** FIGlicious runs on the Seeed Studio XIAO ESP32-C5. The touchscreen edition is **4 Fig**; the compact OLED edition is **One Fig**.

The firmware uses only observations reported by connected hardware. A missing GPS fix, SD card, or radio receiver is shown as unavailable instead of being replaced with sample data.
Hardware editions
Component	4 Fig	One Fig
Controller	Seeed Studio XIAO ESP32-C5	Seeed Studio XIAO ESP32-C5
Onboard radio	Dual-band 2.4/5 GHz Wi-Fi and BLE	Dual-band 2.4/5 GHz Wi-Fi and BLE
Display	480×320 ST7796S SPI TFT	Approx. 0.96-inch 128×64 I²C OLED (controller to be confirmed)
Local input	XPT2046 resistive touch	One momentary multifunction button
Storage	SPI full-size SD slot on the display assembly	Separate six-pin SPI SD module
GPS	ATGM336H, receive-only UART	ATGM336H, receive-only UART
Audio	Proposed two-pin passive piezo buzzer	Proposed two-pin passive piezo buzzer
Browser dashboard	Existing implementation	Shared dashboard intended
Firmware status	Builds; hardware behavior unverified	Builds; hardware behavior unverified


4 Fig and One Fig are hardware editions, not independent semantic version numbers. The ESP32-C5 targets link the validated project-local Wi-Fi archive; the two-USB 2.8-inch CYD links the installed ESP32 archive.

The following descriptions of touchscreen firmware features refer to the existing 4 Fig source unless explicitly identified as One Fig features.

The existing 4 Fig on-device UI is implemented in src/ui.cpp. Its cyberpunk pig theme uses a code-drawn mascot, dark purple panels, pink/cyan accents and neon control borders. No external artwork is required. Preview images under docs/ui/pig-*.png use clearly synthetic fixture data. I regenerate those visual previews with bash scripts/preview_ui.sh; that script does not initialize radios or run firmware tests.

FIGlicious adds a local browser dashboard over an existing trusted Wi-Fi connection, with live scan state, selectable AP/client/BLE radar, capture counters and local sighting history. The PIGotchi companion is available from the web tab or by tapping the pig on the 4 Fig native screen. One Fig has a compact PIGotchi status page on its OLED. Repeated sightings produce review cues with explicit limits; they do not establish that a device is tracking me. See [web UI, PIGotchi and guard details](docs/piglicious-web.md) for connection/setup, persistence, resource limits and hidden-SSID evidence.

[Tattle Tale](docs/tattle-tale.md) adds passive hidden-SSID evidence, manual-reboot/client-reconnection observation windows, per-AP client names and last-observed IPs, and advertised TSF-derived age. Hidden names remain bold and badged in the web UI after recovery. Findings include packet references and observed outcomes; missing traffic is not reported as proof of failure. Reboots remain manual.
Radio-use confirmation
The radio interface is designed for lab use only. Before I start a radio scan, I must check the box and press Confirm:
I confirm I will use this device only in a lab or on systems I am authorized to assess. Active reconnect tests are manually started and record received authentication evidence.

The confirmation is saved on the device. Scanning stays locked until confirmed. Discovery and Tattle Tale observation are passive. The 4 Fig target monitor offers a bounded reconnect transmission for a selected AP/client; the device records attempts separately from received evidence. Hardware transmission has not been verified.
Packet capture and reconnection logs
When I start scanning with an SD card mounted, the firmware also records raw received Wi-Fi frames to /capture-NNNNN.pcap and a matching /capture-NNNNN.csv index. The index includes SSID when known, AP/client/transmitter/receiver MACs, the XIAO observer MAC, GPS-derived UTC when fresh, receive uptime, GPS-fix status, the observer location, channel and RSSI. AP-location estimates are separate fields labeled strongest_signal_observer_fix, with their supporting time, RSSI and fix count. They are approximate observation-based estimates, not surveyed AP coordinates. Authentication/association events, visible PMKIDs and EAPOL-Key message hints are marked. Encrypted bytes are preserved as received.

Open a Wi-Fi contact and choose TARGET & MONITOR to hold its channel. Cycle the scope through CHANNEL, AP, and observed CLIENT addresses. CHANNEL watches all received traffic on the held channel for 16 seconds without transmitting. AP and CLIENT scopes make at most three reconnect attempts over 16 seconds and limit transmit power to 8 dBm, restoring the prior setting afterward. `/reconnect-NNNNN.csv` records scope and attempt results; the PCAP/CSV pair preserves received EAPOL, M1–M4 hints, and PMKID evidence. An accepted transmit call does not prove a disconnect. A "full" result requires ordered M1–M4 hints for one AP/client pair with matching replay counters; it is still capture evidence, not cryptographic validation. RESUME SCAN returns to channel discovery.

Hidden networks appear by BSSID until a name is observed; the revealed name stays bold and violet. Network markers use gold for starred favorites, amber for entries matching the saved OUI watch list, blue for partial handshake evidence, green for full M1–M4 evidence, pink for PMKID, and violet for PMKID plus full evidence. The local dashboard can star APs and edit the OUI list. Multiple markers can appear together. The scanner uses a new random locally administered Wi-Fi station MAC on each boot and records that observer MAC with captures.

See [packet capture details](docs/packet-capture.md) for the log schema, timing, resource limits and interpretation. Captures are independent of the 100-contact UI cache. Physical-device operation remains unverified.
4 Fig headless startup
At boot, the firmware reads the ST7796S display ID. If no supported display responds, it skips touch calibration and enables the web UI automatically. Failed touch calibration also falls back to headless mode. Saved trusted Wi-Fi credentials are tried first. With no saved network, or after a 20-second connection timeout, the setup hotspot starts:
- Network: Figlicious
- Password: FigNewtons-Setup (case sensitive)
- Setup address: http://192.168.4.1/
- Browser login: FIG / Newtons (case sensitive)
On a display equipped board, confirm lab use, open SETUP, and switch FIGLICIOUS WEB WIFI on. In Connection & captures, save the trusted network. After joining it, open the hostname shown in the browser's connection message. USB serial at 115200 baud also prints the address. The browser uses the same login in setup, headless, and screen modes. The setup hotspot is for configuration; dashboard scanning controls become available after setup and lab-use confirmation.

Automatic screen detection requires TFT SDO connected to the shared D9/GPIO9 MISO line. A display without read-back cannot be distinguished from an absent display; add -DFIGLICIOUS_FORCE_DISPLAY to PlatformIO build_flags for an existing write-only screen installation. No extra detection pin is assigned. GPS is optional. Without SD, setup and live scanning work, but captures, saved history and observation logs are unavailable. Physical headless operation remains unverified.

One Fig uses an SSD1306 OLED and button instead of the TFT and touchscreen. Its web Wi-Fi starts automatically at boot, including when the OLED is unavailable. The OLED status `W:AP WEB:ON` means the setup hotspot is active; `W:ON WEB:ON` means it joined the saved trusted Wi-Fi. With no saved network, or after a 20-second failed connection, join `Figlicious` using `FigNewtons-Setup`, then open `http://192.168.4.1/` and log in as `FIG` / `Newtons`. Before lab use is confirmed, a short button press alternates between the lab notice and Wi-Fi setup instructions. Hold the button for one second to review the lab confirmation, then hold it again for one second to confirm. The web setup can also confirm lab use. Save a trusted Wi-Fi network in **Connection & captures**. The setup hotspot then closes; reconnect your phone or computer to that trusted network. USB serial at 115200 baud prints the dashboard address after the device joins it. The firmware retries OLED detection after a failed startup probe. Physical operation has not been tested.
Hardware pinout
Both editions preserve the existing SD SPI, GPS UART and proposed buzzer assignments. The pin numbers below follow my existing XIAO ESP32-C5 design reference; no existing TFT, touch, SD or GPS signal is remapped on 4 Fig. One Fig replaces the TFT and touch hardware with an OLED and a button.
XIAO pin	GPIO	4 Fig	One Fig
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


4 Fig — TFT and touchscreen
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
One Fig — OLED and multifunction button
One Fig replaces the SPI TFT and XPT2046 touchscreen with a four-pin I²C OLED and a momentary button. The SD card uses its own six-pin SPI breakout. I keep D2/GPIO25 and D3/GPIO7 unused to avoid introducing loads on those boot-time sampled pins.
OLED display
OLED pin	XIAO ESP32-C5	Notes
VCC	3V3	Use a 3.3 V-compatible module
GND	GND	Common ground
SDA	D0 / GPIO1	I²C data
SCL	D1 / GPIO0	I²C clock


The OLED driver assumes a 128×64 SSD1306 and probes I²C addresses 0x3C and 0x3D at 100 kHz. An I²C response does not identify the controller; an SH1106 needs a different driver. Confirm the controller, resolution, address, wiring and pull-ups on the actual module. The yellow/blue coloring alone does not identify its controller.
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


The button uses INPUT_PULLUP with an active-low pressed state. For a four-leg tactile switch, I use contacts on opposite electrical sides of the switch. The firmware debounces mutually exclusive press events.
Gesture	Action
Short press	Cycle OLED pages
Double press	Toggle buzzer mute
Long press (approximately 1 second)	Start or pause authorized scanning after lab-use confirmation
Extended press (approximately 3 seconds)	Open settings


The OLED pages show PIGotchi, Wi-Fi, BLE discovery, GPS, and SD/capture status. The upper 16 pixels show Wi-Fi, WebUI, Bluetooth, SD, GPS and battery status; battery is unavailable until a monitor is installed. In settings, short presses select Sound, Bluetooth, or Exit; a one-second hold activates the selection. Bluetooth is off at boot, and enabling it pauses BLE discovery until disabled.

Bluetooth pairing requires the PIN shown on the OLED and an encrypted, authenticated connection. The BLE service `34edb0a1-2764-42bd-a706-c612878dc9e1` exposes the WebUI URL at characteristic `34edb0a2-2764-42bd-a706-c612878dc9e1`. A companion app can read it after pairing; no companion app is included. The phone must also connect to the device's WebUI over Wi-Fi, and the URL can be empty until the WebUI is ready.

The passive piezo plays distinct startup, new-network, WebUI-visit, error and OUI-match cues. Sound can be disabled in settings or muted with a double press. HTTP Basic authentication has no login event, so the WebUI sound approximates sign-in with a rate-limited authenticated dashboard visit. The OUI list in `src/contact_store.cpp` is empty until specific prefixes are supplied. A match is only a vendor hint, not proof of a camera, drone or threat. The five-press gesture is unassigned.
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
4 Fig — existing build target
I build the existing C5 firmware with PlatformIO:
pio run -e wardriver
The resulting application image is .pio/build/wardriver/firmware.bin. To flash from PlatformIO when the XIAO is connected:
pio run -e wardriver -t upload
I do not call an image flashable until the build completes successfully. I have not tested this firmware on connected hardware. The existing wardriver target predates the proposed buzzer assignment; it is not evidence that buzzer support has been implemented.
One Fig — compact OLED target
Run `pio run -e onefig` for the XIAO ESP32-C5 OLED/button build.

For the 2.8 Newtons ESP32-2432S028 with Micro USB and USB C, run `pio run -e cyd28`. This profile assumes an ST7789 panel; `cyd28-ili9341` is available for ILI9341 batches. The display, touch and SD card have separate wiring, and an optional GPS connects with its TX to GPIO35. With no GPS receiver the UI and scanning continue without a location fix. Without SD, scanning still works but PCAP and logs are unavailable. `cyd28-2usb` remains an alias for `cyd28`. The two-USB CYD build starts Wi-Fi without BLE because the installed Bluedroid stack panicked during boot on the connected board. BLE can be built for further testing with `-DFIGLICIOUS_CYD28_ENABLE_BLE=1`; its startup is not verified.

After the ESP32-2432S028 build, `pio run -e nm-c5-cyd` builds 2.8 Newtons for the NM-CYD-C5. Its display, touch and SD slot share SPI2; optional GPS TX connects to GPIO5. This target uses the ST7789 panel and 16 MB flash profile. Both 2.8 Newtons targets require physical display, touch, SD, GPS and radio checks.
SDK and library policy
The ESP32-C5 targets use `updated-lib/libnet80211.a`, validated as a RISC-V archive before linking. The ESP32 CYD uses the installed framework archive for its different processor. Packaging checks the selected archive and records its checksum. Radio behavior still requires physical testing.
Versioned beta builds
The single version source is VERSION. Run `pio run -e wardriver` for 4 Fig. See [beta build notes](docs/beta-builds.md) for target-specific outputs.

Once both profiles are implemented, I intend to distinguish hardware editions in the package path and binary filenames to prevent flashing the wrong configuration. Proposed layout:
builds/XiaoC5/<version>/
├── 4Fig/
│   └── figlicious-4Fig-XIAO-ESP32-C5-<version>-full.bin
└── OneFig/
    └── figlicious-OneFig-XIAO-ESP32-C5-<version>-full.bin
Each edition will retain its own individual images, checksums, offsets and source fingerprint. This layout is proposed; the existing packaging scripts have not been changed. Hardware-specific builds use the same SemVer version for the corresponding source release.
Next steps
- Confirm the OLED controller, I²C address, SD breakout voltage requirements and passive piezo rating.
- Implement and validate shared buzzer support on both editions.
- Build and test each edition independently, including startup, GPS, SD, UI and browser fallback.
- Update packaging to identify each hardware edition and preserve build provenance.
- Verify reconnect transmission on physical hardware.
- Add active PMKID/handshake testing.
- Add a combined handshake and reconnect test.
The remaining features are planned. Active PMKID association checks are not in this beta.
