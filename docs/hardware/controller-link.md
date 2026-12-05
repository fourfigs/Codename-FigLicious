# S3-to-C5 communication contract

## Electrical connection

The controllers use a dedicated 3.3 V UART with a common ground.

| XIAO ESP32-S3 | Waveshare ESP32-C5 |
| --- | --- |
| D6 / GPIO43 TX | GPIO24 RX |
| D7 / GPIO44 RX | GPIO26 TX |
| GND | GND |

Do not connect either UART signal to 5 V. The shared 5 V power system and the
UART are separate concerns.

## Controller authority

- The S3 owns global application state, radio scheduling, and mode selection.
- The C5 owns display rendering, touch sampling, GPS parsing, storage access,
  Wi-Fi/BLE scanning, and the E01 driver.
- The C5 reports observations and user input; it does not independently change
  system-wide radio policy.

## Bring-up transport

The first implementation uses 115200 baud, 8 data bits, no parity, and one stop
bit. Messages are newline-delimited UTF-8 JSON during hardware bring-up. This is
intentionally inspectable with a serial terminal. A length-prefixed binary
transport may replace it only after message behavior is stable and measured
throughput requires it.

Every message includes:

```json
{"v":1,"type":"heartbeat","seq":42,"source":"c5","payload":{}}
```

| Field | Contract |
| --- | --- |
| `v` | Protocol version; initially `1`. |
| `type` | Stable message name. |
| `seq` | Monotonically increasing sender-local sequence number. |
| `source` | `s3` or `c5`. |
| `payload` | Type-specific object. |

Malformed, oversized, or unsupported messages are discarded and counted. A
single JSON line is limited to 1024 bytes during bring-up.

## Initial message set

| Direction | Type | Purpose |
| --- | --- | --- |
| Both | `hello` | Firmware version, board identity, and supported protocol version. |
| Both | `heartbeat` | Uptime, free memory, and health flags. |
| S3 → C5 | `dashboard_state` | Authoritative values to render. |
| S3 → C5 | `radio_grant` | Permission and time limit for an external-radio operation. |
| S3 → C5 | `radio_stop` | Immediate cancellation of C5 radio activity. |
| C5 → S3 | `input_event` | Touch or local control input. |
| C5 → S3 | `gps_fix` | Parsed position, time, fix quality, and satellite count. |
| C5 → S3 | `scan_summary` | Bounded Wi-Fi/BLE observation summary. |
| C5 → S3 | `storage_status` | Card presence, capacity, and write errors. |
| C5 → S3 | `fault` | Brownout, reset cause, bus error, or peripheral failure. |

## Startup behavior

1. Each controller boots independently into a safe state with transmitters off.
2. Each sends `hello` and waits for a compatible peer.
3. The C5 renders the dashboard even when the S3 is absent, showing the link as
   offline and presenting no fabricated live data.
4. The S3 sends a complete `dashboard_state` after the handshake.
5. A missing heartbeat marks the peer offline and revokes outstanding radio
   grants.

## Future hardening

Before field use, add framing with explicit length and CRC, acknowledgements for
state-changing commands, bounded retransmission, and fuzz tests for both
parsers. Those changes belong in a protocol-specific branch rather than the
initial hardware bring-up.
