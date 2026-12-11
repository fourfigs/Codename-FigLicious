# 03 - Wireless Protocols, Capture Logic & Logging Standards

## 802.11 Wi-Fi Auditing & Capture Rules
- **Frame Validation:** Always parse 802.11 Frame Control (type/subtype), sequence control, and tagged Information Elements (IEs) with strict bounds checking against captured packet length before reading fields.
- **PMKID Elicitation & Parsing:**
  - Support both passive EAPOL M1 observation and active clientless Open Auth -> Association / Reassociation Request flows using the radio's configured STA MAC so hardware 802.11 ACKs are generated reliably.
  - Match the target AP's advertised RSN IE capabilities (pairwise cipher, group cipher, AKM suite) when building Association Requests to avoid IE mismatch rejections.
  - Validate extracted PMKIDs from EAPOL M1 Key Data (tag `0xDD`, OUI `00-0F-AC`, data type `0x04`) and ensure the 16-byte PMKID is non-zero before saving.
- **4-Way EAPOL Handshake Capture:**
  - Track EAPOL-Key messages M1, M2, M3, and M4 per `(BSSID, STA_MAC)` session using Key Info flags and Replay Counters.
  - Only mark a handshake complete/crackable when a valid nonce + MIC pair from the same exchange is captured (e.g., M1+M2 or M2+M3 with matching replay counter).
- **Hidden SSID Deobfuscation:**
  - Track hidden APs (beacons with zero-length SSID IE or null-filled SSID bytes) by BSSID and channel.
  - Correlate and backfill the ESSID automatically when a matching directed Probe Request, Probe Response, Association Request, or Reassociation Request is observed for that BSSID.

## BLE Auditing & Privacy Awareness
- Parse advertising PDUs (`ADV_IND`, `ADV_NONCONN_IND`, `ADV_SCAN_IND`, `SCAN_RSP`) with strict AD-structure length bounds checking.
- Do not rely solely on MAC addresses for device identity tracking: distinguish Public, Random Static, and Resolvable Private Addresses (RPA) and fingerprint devices across MAC rotations using manufacturer data, service UUIDs, appearance, and advertising intervals.

## Storage, Deduplication & Output Formats
- **Deduplication:** Maintain a bounded in-memory hash/ring cache of recently captured `(BSSID, STA_MAC, PMKID/Handshake)` and `(BSSID, SSID)` entries to prevent duplicate writes during dense captures.
- **File Formats:**
  - **PCAP:** Write valid standard `.pcap` global headers and per-packet headers (using `DLT_IEEE802_11` or `DLT_IEEE802_11_RADIO`), including the target Beacon frame alongside captured EAPOL/PMKID frames so downstream tools (`hcxpcapngtool`, Wireshark) can resolve the ESSID immediately.
  - **Wardriving / Telemetry Logs:** Maintain strict schema compatibility for WiGLE CSV (`WigleWifi-1.4` / `1.6` header format) and JSON/wardrift logs.
- **GNSS & Filesystem Resilience:**
  - If the ATGM336H GNSS module lacks a valid 3D/2D fix, log default/null coordinates cleanly without stalling packet capture or dropping handshakes.
  - Flush/sync PCAP and log file buffers periodically on the storage worker task so sudden power loss does not corrupt the entire capture file.