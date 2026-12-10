# Tattle Tale

Tattle Tale adds a passive observation view for hidden and visible APs on the XIAO screen and in PIG-licious. The target is an AP BSSID, optionally narrowed to one previously observed client. The CYD/new-board port is outside this change.

## Observation windows

The web UI offers Packet observation (60 seconds), Extended management-frame watch (180 seconds), Manual AP/router reboot watch (300 seconds), and Manual client reconnection watch (180 seconds). Reboot the lab AP/router yourself or reconnect a lab client through its own controls while the window runs. Tattle Tale does not initiate disconnects, credential attempts, reboots or an escalating reveal sequence.

The scanner visits the selected AP's channel and stops starting BLE scans during the window. A scan already in progress may finish first. While using trusted-LAN dashboard access, the driver still returns to its home channel. Results are filtered by the selected BSSID, but a single radio cannot guarantee continuous reception. Leave any existing held-channel mode before starting a watch. A completed window restores the prior scan state; stop/cancel and capture errors are reported separately.

When the tested AP also carries the dashboard connection, the browser can become unreachable while the AP is off. The firmware keeps its observation window and defers fallback to the setup hotspot until the watch finishes. Automatic station reconnection/channel occupancy can still interrupt reception. A lost web connection, absent beacon, or absent client frame is not a failed-reconnection verdict.

## Name evidence and hidden markers

Nonempty SSID bytes from received beacons, probe responses, association requests and reassociation requests can appear as evidence. A received frame must identify the selected BSSID, fall inside the observation window, parse without the metadata parser's malformed flag, and have been written to the normal PCAP/CSV capture before it is referenced as evidence. Scan-cache names and directed probe-request names alone are not treated as a new disclosure.

Each retained evidence item includes the display name, lossless SSID hex, frame type, packet number within the referenced PCAP, UTC when available, receive uptime, observer coordinates when available, and capture filename. Up to eight distinct SSID/frame-type pairs are shown per watch; the normal raw capture retains other received frames. Association-request names are client-supplied claims, while beacon/probe-response names are AP-advertised claims. Neither is cryptographic proof of AP ownership. Conflicting names remain visible as separate evidence.

A hidden-network name is bold and marked Hidden or Previously hidden even after a name is observed. If no name is observed, the field remains unresolved. The completion view offers passive next steps such as extended observation, better reception, or watching a manual client reconnection. It does not claim that every possible network behavior has been exhausted.

The XIAO's AP detail screen has a TATTLE TALE button. The native view has general/client selection, a packet-watch action, a reconnection-watch action, progress, and an evidence count. The web view provides the full evidence list and client table. Bold text and the historical-hidden badge are web presentation; the native screen uses the hidden marker and pink name treatment.

## Reboot and reconnection results

Results are reported strictly from captured traffic:

- Association success response observed: a status-zero association/reassociation response addressed to that client was captured.
- Explicit association rejection observed: a nonzero status response was captured. The latest observed status is displayed, with a rejection counter.
- Client traffic observed; association not seen: client-transmitted data was received without the relevant association response.
- Association request observed; response not seen, or No reconnect observed: evidence was incomplete. Neither means the client could not reconnect.

EAPOL counts indicate received EAPOL frames; they do not validate a complete four-way handshake or successful application access. General watches show outcomes for up to 24 observed client addresses. A beacon gap/return and an advertised timer decrease are reported as observations, not proof of a reboot. No manual success assertions are added, and DHCP/application-service recovery is not inferred from Wi-Fi association.

## Device name and IP

The network table shows Device Name, MAC, and IP (last observed). Device Name and IP are empty until a supported readable packet supplies them. The inventory uses DHCP client hostnames, client-transmitted IPv4 source addresses, ARP sender addresses matched to the transmitting station, and unicast DHCP acknowledgments matched to an already observed wireless client's MAC. Requested DHCP addresses are not treated as assigned addresses. Encrypted frames, fragmented payloads and A-MSDU payloads are not decoded for these facts. This initial decoder does not supply IPv6 addresses or encrypted DHCP/DNS names.

Names, addresses and packet sources are observed claims; spoofing or stale leases can make them inaccurate. The table does not assert that every historical client is currently associated. Per-client reconnection-watch controls require that client to be in the current live cache for the selected BSSID.

Per-AP/client snapshots live under `/pig-clients/<AP-MAC>/<client-MAC>.bin` on SD, with a version marker and CRC. A temporary snapshot is written first; a valid temporary snapshot can be read if power loss interrupted replacement. These files supply previously observed values after a later scan/boot. Radio-location history remains in its separate journal without changing that journal's layout.

## Advertised timer

AP beacons/probe responses can expose a 64-bit timestamp. The web channel-scan results, AP details, and native scan cards show the converted duration as **TSF age** or **TSF-derived age**. Unknown values are blank in the web table and omitted from native scan cards. Values are the last received sample; the UI does not advance them while reception is absent. The web scan table exposes sample age in a tooltip when available. It is the advertised synchronization timer, not confirmed OS uptime. A decrease can have causes other than a device reboot. The raw CSV adds `ap_tsf_us`, and Tattle Tale records observed decreases with a packet reference. See the primary [Wireshark 802.11 field reference](https://www.wireshark.org/docs/dfref/w/wlan.html) for `wlan.fixed.timestamp`.

## Saved files and status

Each run writes `/tattle-NNNNN.csv` with start, name-evidence, association-result, timer-change and completion/cancellation/error events. Packet references point to the existing capture pair. Capture downloads require pausing scanning. If the XIAO itself loses power, the missing completion event distinguishes an interrupted run; the current live watch summary is not automatically resumed from SD. Raw capture and client metadata have the durability limits described in the other project notes.

The host UI previews use synthetic data. Versioned beta packages and compilation instructions are described in [beta build notes](beta-builds.md). No physical-device or radio reboot test has been performed. The earlier `release/figlicious.bin` is not the current beta.
