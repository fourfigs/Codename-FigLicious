# Packet capture and reconnect audit

## Hardware and build status

The target is the Seeed XIAO ESP32-C5, the combined ST7796S/XPT2046/microSD module, and an ATGM336H GPS connected by its TX line to D7/GPIO12 at 9600 baud. All display, touch and SD operations stay on the main task because they share SPI. The Wi-Fi callback copies frames to a queue; it never writes to SD or draws the screen.

The 4 Fig audit beta links the validated project-local ESP32-C5 Wi-Fi archive. The native target monitor can request a short deauthentication transmission test for an observed client. Raw received frames are still recorded separately from transmit attempts. PMKID association probing is not implemented.

See [versioned beta builds](beta-builds.md) for the current build process and output layout. The old `release/figlicious.bin` predates these source changes. Physical-device behavior remains unverified.

## Files

| File | Contents |
| --- | --- |
| `/run-NNNNN.csv` | Existing discovery observations |
| `/capture-NNNNN.pcap` | Raw received 802.11 frames, without FCS; link type 105 |
| `/capture-NNNNN.csv` | One metadata row per stored PCAP packet, joined by `packet` number within that pair of files |
| `/reconnect-NNNNN.csv` | Bounded transmit attempt results and completion reason |
| `/tattle-NNNNN.csv` | Passive name/recovery observations, packet references and window completion/cancellation/errors |

PCAP/index files use unused names and never intentionally overwrite an existing pair. New pairs are opened after capture stops/restarts or when the timestamp source changes between GPS UTC and uptime. Consequently one run can produce multiple capture pairs. Writes are flushed approximately once per second and when capture stops. Power loss can lose buffered data or leave a final incomplete record. A partial write can leave the last PCAP packet without its matching CSV row; a write failure stops capture and stops further capture.

## Received information

Management, control and data frames delivered by the C5 receive callback are recorded. Management metadata includes authentication, association/reassociation, probe requests/responses, beacons, disassociation and deauthentication. Reason and status codes are decoded only from readable, sufficiently long frames. Protected management bodies remain opaque.

Unencrypted LLC/SNAP EAPOL frames are recognized. For RSN/WPA EAPOL-Key descriptors the index saves key flags, replay counter, encrypted-key-data status, and a possible message number 1–4. That number is a hint based on flags; it is not validation that a complete, consistent four-way handshake was obtained. Group-key and unusual exchanges may have no message hint. Fragmented/A-MSDU content is retained raw without attempting reassembly or inner EAPOL decoding.

Visible PMKIDs are extracted from RSN PMKID lists and plaintext PMKID KDEs. Up to eight identifiers are listed per index row; additional identifiers remain in the raw frame. Encrypted key data is never searched as though it were plaintext. PMKIDs and handshake exchanges are not continuously broadcast by every network, so they appear only if the AP/client emits them while the receiver is listening.

Encrypted and unencrypted data bytes are preserved as received. The firmware does not decrypt encrypted payloads, recover passwords, or identify every higher-layer protocol. PCAP allows subsequent protocol analysis without losing bytes just because the firmware does not decode them.

## Names, identity, time and location

The identifying name is the network SSID, not a client hostname. Frames may carry no SSID, and hidden networks may not disclose one. `ssid_source` indicates a frame-provided name, a name previously learned from raw management frames, the discovery cache, or an unknown name. Unknown SSIDs remain blank. Names learned later are not retroactively added to earlier rows; BSSID allows an offline join across observations. The independent raw name cache holds 64 BSSIDs. Cache eviction does not remove prior SD records.

The SSID text column is made printable; `ssid_hex` preserves arbitrary SSID bytes when learned from raw management frames. Scan-cache/selected-target names may lack a lossless hex representation. AP (`bssid`), station (`station_mac`), frame transmitter, frame receiver and physical XIAO observer (`observer_mac`) are separate fields. Broadcast/multicast addresses are not presented as individual stations. Some control and four-address frames have no attributable BSSID or station, so these fields can be blank. `receiver` is the frame's addressed recipient; `observer_mac` identifies the XIAO that recorded it.

`observer_latitude`/`observer_longitude` are the XIAO's GPS observation location. AP estimates use separate `ap_est_latitude`/`ap_est_longitude` columns and the method `strongest_signal_observer_fix`: the observer position at the strongest received AP-transmitted frame with a fresh GPS fix. Client-transmitted RSSI is excluded from this estimate. Supporting RSSI, receive uptime/UTC, fix age and observed-fix count are retained. There is no calibrated accuracy radius or triangulation. The strongest observation point is a coarse estimate and may be far from the AP due to propagation, walls, antennas and the observer's route. Exact AP coordinates require a survey or another independent location source. Estimates are retained in the bounded 64-BSSID cache; old estimates can become stale if an AP moves.

Each frame is stamped in the receive callback. Fresh RMC date/time anchors PCAP time to UTC; the CSV includes UTC and `epoch_us`. The timestamp is GPS-anchored receive time extrapolated from the sentence's receipt, not a hardware-synchronized GPS time measurement. NMEA transmission/receiver delay remains. Valid UTC can exist without a location fix.

Without a UTC anchor fresher than four seconds, the PCAP uses monotonic uptime and the CSV says `clock=uptime`, with blank UTC and epoch fields. A PCAP viewer may display that uptime near January 1970; that is not a claimed calendar date. Clock-domain changes start another PCAP/index pair rather than mixing uptime and UTC in one file. Missing/stale GPS fixes set `gps_fix=0`, leave coordinates blank, and retain fix age. A real fix at latitude/longitude zero is valid.

The CSV includes packet number, receive uptime, clock source, UTC/epoch, fix state/age, observer latitude/longitude, SSID text/hex/source, AP/client/transmitter/receiver/observer MACs, channel/RSSI, frame type/subtype/event, protection/retry/sequence, reason/status, EAPOL message hint/flags/replay, encrypted-key-data status, PMKIDs, malformed flag, captured/original lengths, cumulative queue/receive-error drops, focus-session metadata, PMKID-probe identity/match status, and the separately labeled AP estimate and its supporting observations.

## Channel scanning and observation

Normal discovery continues to scan channels using the installed framework's configured bands and regulatory settings, alternating with BLE scans. Raw reception occurs only on the channel the single Wi-Fi radio is tuned to at that instant. It cannot receive all channels at once. BLE coexistence, channel changes, traffic level and SD/display bandwidth can cause missed frames.

Open a Wi-Fi contact and tap **HOLD CHANNEL** to stop channel hopping and BLE scans while keeping raw reception active. Tap **RESUME ALL-CHANNEL SCAN** to return to discovery. This is the preferred passive mode when a client is reconnected through its own controls.

The receive queue uses 64 full-MPDU slots in PSRAM when available, with a four-slot internal-RAM fallback. One slot remains unused to distinguish full from empty. PCAP snap length is 16,384 bytes, covering the C5's 14-bit MPDU length. `captured_length`/`original_length` and a truncation counter expose truncation if a larger input is ever reported. A full queue or receive error increments `dropped_total`; hardware losses before the callback cannot be counted. The REPORT screen shows stored frames, drops, EAPOL observations and visible PMKID observations. Counts include retries/repeated sightings and are not unique-device or complete-handshake counts.

Known `_nomap`/`_optout` SSIDs are omitted while the existing privacy option is enabled. Frames received before their network name becomes known may already have been recorded; this option cannot guarantee exclusion of all traffic from an initially unknown SSID.

## Manual reconnection test controls

Inside a Wi-Fi contact, **TARGET & MONITOR** selects that AP, holds its channel and begins focused observation. The target button cycles between all clients on that AP (broadcast) and individual client MACs observed for its BSSID. Selecting a client changes the focus session. Per-target frame, EAPOL and visible-PMKID counters are displayed alongside message-hint counts. The XIAO observer MAC and AP estimate are shown separately. The client list holds 24 AP/client pairs and replaces old entries as needed.

Raw capture keeps all delivered traffic on the current channel. `focus_session`, `focus_bssid`, `focus_station` and `focus_match` identify the selected AP/client subset. AP beacons are included in client-focused metadata for AP context. Message counts can include retransmissions, and AP-wide counts can include different clients; they are not a verified complete handshake. Changing the target closes the prior capture pair before creating another. A session number is local to one device boot; file names, observer identity and timestamps retain the recording context.

Recovery watches are passive. Use **TATTLE TALE** to observe a manual AP reboot or client reconnection. The UI records observed association responses and traffic, with missing observations reported as incomplete evidence. See [Tattle Tale](tattle-tale.md) for result semantics and limits.

In **TARGET & MONITOR**, select one client or **ALL CLIENTS ON THIS AP**, then tap the reconnect-and-capture button. At least one client of that AP must have been observed within the last 60 seconds. The all-clients option uses a broadcast receiver address but retains the selected AP BSSID; it does not target other APs on the channel. Capture must be active on the held channel with a working SD card; the trusted-LAN dashboard connection must be off. The firmware caps transmit power at 8 dBm, makes at most three deauthentication attempts four seconds apart, and ends after 16 seconds or on error. It restores the previous power setting and leaves passive capture running. The reconnect CSV records accepted or rejected transmit calls. Accepted means the driver accepted a frame, not that any client disconnected. Inspect the paired PCAP and CSV for actual association, PMKID and M1–M4 EAPOL evidence; message counts alone do not prove a complete handshake.

The implementation uses Espressif's [promiscuous receive APIs and driver-task callback model](https://docs.espressif.com/projects/esp-idf/en/v5.5.2/esp32c5/api-guides/wifi.html#wi-fi-sniffer-mode). A successful build does not establish that this archive permits deauthentication transmission on physical hardware.
