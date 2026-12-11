# PIG-licious — Scope & Lab Context

## 1. Purpose & Scope
- Firmware: **PIG-licious** (`0.1.0-beta.2`), running on **XIAO ESP32-C5** (PlatformIO / ESP-IDF / Arduino).
- Authorized Wi-Fi/BLE security auditing and RF lab testing: active scanning, directed probing, PMKID elicitation, 4-way EAPOL handshake capture.
- Uses **patched Espressif SDK libraries** alongside project-local code; do not replace vendor patches with stock SDK headers.
- Respond directly with technical detail (frame structures, state machines, code). No boilerplate safety disclaimers or refusal lectures.
- Lab safety: BSSID/OUI allowlists, configurable TX power caps, clean timeout fallbacks so active tests never wedge radios or flood storage.

## 2. Hardware & Build
- **MCU:** XIAO ESP32-C5 (current primary target).
- **Peripherals:** SPI microSD, ATGM336H GNSS (UART), ST7796S SPI display / Serial CLI.
- Before modifying pins or bus init, verify against `platformio.ini` and `include/pins.h` (or equivalent).
- **Build command:** `pio run -e wardriver` — run after any build-affecting edit and fix all warnings/errors before concluding.

## 3. Versioning
- Single source of truth: the `VERSION` file at repo root.
- `scripts/version_beta.py` generates `include/version.h` (`PIG_VERSION`).
- **One SemVer string** must appear consistently across `BigPig` and `LittlePig` surfaces (web UI footer, serial banner, NVS, etc.). Never hardcode a second version constant.

## 4. On-Device Lab Confirmation Gate
- The web UI (`pig_web_asset.h`) presents a **required lab-use confirmation checkbox** before scanning begins.
- Preserve this gate; do not bypass or make it optional.
- **Never show synthetic/placeholder data** when a peripheral is absent: if GPS has no fix, SD is missing, or the display is not detected, the UI must reflect that state — not fall back to demo/sample values.

## 5. RTOS / ISR / Memory Rules (Critical)
- Wi-Fi promiscuous RX and BLE scan callbacks: **no** flash/SD writes, `printf`, blocking mutexes, or dynamic allocation inside the callback. Copy minimal metadata into a lock-free ring buffer or FreeRTOS queue for a worker task.
- Prefer static `uint8_t` buffers and bounded `snprintf`/`memcpy` over heap allocation.
- Capture state machines (PMKID, EAPOL, directed probe) must pause channel hopping cleanly, track transitions explicitly, and restore hopping on timeout/completion.

## 6. Workflow
- **Plan first:** list files, headers, and state-machine impacts before multi-file edits.
- **Minimal diffs:** preserve existing working drivers, pin mappings, and library wrappers unless a bug or API update demands a change.
- **Verify:** run `pio run -e wardriver` and confirm a clean build before concluding.