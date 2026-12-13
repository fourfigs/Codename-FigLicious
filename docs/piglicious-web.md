# FIGlicious, PIGotchi and repeated sightings

## Status

The firmware source now contains the embedded FIGlicious dashboard, local SD sighting history, observed Wi-Fi-client contacts, and a PIGotchi companion screen. The dashboard is in `web/index.html` and embedded into program flash by `scripts/embed_web.py`. It has no CDN assets, external scripts or cloud service.

Visual previews use the explicit `?demo=1` mode, which never fetches a device API or performs radio/network tests. Native screen previews use `scripts/preview_ui.sh`, which renders sample state through the actual screen drawing code. The dashboard header embeds the generated Fig Newton logo from `web/figlicious-logo-128.png`; the full-resolution source is in `art/figlicious-fig-newton.png`. The 0.1.0-beta.4 firmware build and host UI/GPS tests pass. Browser integration and physical-device operation remain unverified.

## Connect to an existing trusted Wi-Fi network

1. On 4 Fig, confirm lab use, pause scanning, wait for the current asynchronous scan to finish, then open SETUP and enable **FIGLICIOUS WEB WIFI**. One Fig starts web Wi-Fi automatically at boot; it has no touchscreen SETUP switch. Its OLED shows `W:AP WEB:ON` when the setup hotspot is active and `W:ON WEB:ON` when connected to trusted Wi-Fi. Headless startup also enables web Wi-Fi automatically.
2. With no saved trusted network, or after a 20-second failed connection, the device starts a password-protected setup hotspot. Its name is `Figlicious` and password is `FigNewtons-Setup` (case sensitive).
3. Join that hotspot and open `http://192.168.4.1/`. Log in as `FIG` with `Newtons` (case sensitive). Confirm lab use in **Connection & captures** if not already confirmed.
4. In **Connection & captures**, enter the trusted network's SSID/password. The device leaves the setup hotspot and joins that network.
5. Join the same trusted network. Use the hostname shown in the browser connection message or the address printed over USB serial at 115200 baud or displayed in SETUP. The dashboard login remains `FIG` / `Newtons`. Start or pause scanning from the dashboard or device.

The setup hotspot is not the normal live-scanning transport. Normal operation is a station connection to the user's existing trusted network. Failure to connect for twenty seconds returns to the setup hotspot and pauses scanning, making the failure visible on the device.

Every route requires authentication with `FIG` / `Newtons`. Changes also require the dashboard's custom request header and a matching browser Origin when supplied. Trusted Wi-Fi credentials are saved in the ESP32's NVS, which this project does not configure as encrypted storage. This is a private-LAN interface over HTTP; no Internet forwarding or public hosting is configured.

Background scanning shares one radio with the LAN connection. The dashboard polls state every two seconds with one request in flight and a fifteen-second timeout. It explicitly marks delayed updates rather than presenting old state as fresh. The phase and last received channel describe observations at the update time, not simultaneous reception on every channel. The channel comes from receive metadata; scanning can move on before the next browser update. Espressif documents [background scanning and home-channel visits](https://docs.espressif.com/projects/esp-idf/en/latest/esp32c5/api-guides/wifi-driver/station-scenarios.html).

Active lab radio tests are blocked while web Wi-Fi is enabled because they repurpose the station interface and channel. Disable web Wi-Fi on the device to run those tests. Channel hold while LAN-connected is limited to the current connection channel; a different channel requires disconnecting web Wi-Fi. This limitation is separate from watching ordinary background scans live.

Automatic screen detection requires TFT SDO connected to shared MISO. Use `FIGLICIOUS_FORCE_DISPLAY` for a screen without read-back. See [headless startup](../README.md#headless-startup). SD-dependent features remain unavailable without a card. Physical headless operation is unverified.

## Radar and details

The live radar includes Wi-Fi APs, client stations that actually transmitted a received frame, and BLE advertisements. Client RSSI is taken from client-transmitted frames, not inferred from an AP frame addressed to a client. Selecting a blip opens its available name, kind, address, parent BSSID, observer MAC, RSSI, channel, recency, encounter/session/location counts and trusted/review state.

The native radar renders all entries in its 100-contact live cache, including older entries in a dimmed color, independently of list filtering. Tapping a blip opens its detail screen. List filters can show clients or review cues. New contacts replace the oldest live entry when the cache is full; prior raw records and indexed history remain on SD.

The browser can switch between the live cache and saved history. Saved history is paged from the device, and the browser can filter or search it. Radius represents signal strength; the stable angular layout is decorative and provides no measured bearing, distance, or triangulation. Overlapping blips can be selected through the device list/history table.

The activity feed shows newly received state changes, discoveries, capture increments and queue/RX drop increments. Packet contents remain in PCAP/CSV; the feed is not a promise that the browser receives every packet individually. Capture downloads require scanning to be paused to avoid starving the shared main task and SD bus.

## Local sighting history and guard cues

`/pig-sightings-v1.bin` is an append-only, versioned SD journal of full sighting records with CRC checks. The index is restored incrementally after startup. Incomplete trailing records are overwritten by the next full record; invalid CRC records are skipped. An incompatible header/layout is reported as a history error rather than overwritten. The binary format is local to this firmware layout and is not a portable interchange format.

The normal index holds 4,096 identities in PSRAM, with a 256-identity internal-memory fallback. A bounded record cache holds active entries; history snapshots are written on important changes and periodically while dirty. The UI reports index exhaustion or persistence errors. New discoveries still reach the live cache/raw capture when the history index is full, but additional identities cannot receive persistent frequency analysis until capacity is available. The journal grows over time and is not compacted automatically.

Identity is keyed by address and role: Wi-Fi AP, Wi-Fi client, or BLE device. No attempt is made to identify an owner or silently merge randomized MACs into a claimed physical person/device. Encounter counts distinguish sightings separated by at least ten minutes; a new device boot session also begins an encounter. Boot-session counts are not counts of independent people or independent locations. Timed observation samples are throttled in the active cache to approximately one per thirty seconds; raw packet counts are separate.

Up to eight separated observer-location anchors are retained per identity. Each new anchor must be at least 300 metres from every stored anchor and have a fresh GPS fix, at least four satellites, and HDOP greater than zero and at most three. Repeatedly returning to the same anchor does not count as a new place. Location counters saturate at eight. These are places where the XIAO observed the signal, not locations physically measured on the other device.

A review cue requires an untrusted identity at three or more separated anchors, plus either three or more boot sessions, or four or more separated encounters spanning at least thirty minutes of available UTC. These are explicit heuristics, not a validated stalking/tracker classifier. Common routes, stationary infrastructure visible from several places, shared transport and familiar personal devices can produce repeats. MAC rotation, missed channels, short advertisements, weak reception, missing GPS and limited history capacity can cause missed repeat sightings. This does not implement Apple Find My, Android unwanted-tracker protocol detection, or detection of every commercial tracker.

The dashboard can mark/unmark a device as trusted; the native detail screen offers this for BLE/client contacts. Trusted status is journaled and removes review cues for that identity while retaining history. The XIAO's own observed address is trusted automatically.

## PIGotchi

Tap the pig in the native screen's top-left corner to open PIGotchi. The browser has a PIGotchi tab. Its mood reflects real state: remembering during history restore, concerned on storage errors, watchful when there are review cues, focused during target monitoring, curious while scanning, social while the dashboard is connected, and sleepy while idle. Levels reflect the number of known identities. PIGotchi never starts a radio test, identifies a stalker, or rewards credential capture.

## Hidden SSID evidence

The scanner includes hidden APs. The parser recognizes SSID information elements in beacons, probe responses, association and reassociation requests. Blank and zero-filled SSIDs are treated as unresolved rather than displayed as dot-only names. A readable nonempty name can be retained against the frame's BSSID. Probe-request names are not automatically attributed to an AP because a requested name alone does not establish which AP owns it.

The live API exposes hidden/resolved status and the observed frame type used as name evidence. Raw CSV adds `ssid_hidden`, `ssid_resolved` and `ssid_reveal_evidence`; the raw frame is preserved as supporting evidence. SSID resolution flags are live-cache metadata, while raw CSV retains the evidence across boots. There is no dedicated active hidden-SSID reveal action or SSID dictionary/guessing routine. A client reconnection may expose a name in a readable management exchange, but that is conditional; the existing active PMKID association check requires a known visible SSID. None of these radio behaviors has been verified on hardware in this task.
