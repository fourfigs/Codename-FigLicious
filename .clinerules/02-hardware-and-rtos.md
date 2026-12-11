# 02 - Hardware Architecture, Buses & RTOS Constraints

## Target Hardware & Build System
- **Build Environment:** PlatformIO / ESP-IDF / Arduino Core (verify exact framework flags in `platformio.ini` before calling SDK APIs).
- **Primary Controller:** Seeed Studio XIAO ESP32-C5 nodes for parallel 2.4 GHz and 5 GHz Wi-Fi promiscuous scanning, frame injection, and BLE auditing.
- **Proposed future upgrades / Radios:**
  *Main MCU:*
  -Seeed Studio XIAO ESP32-S3 (Master coordinator, storage, GNSS, UI/telemetry, and optional Wio-SX1262 LoRa). **Both Pigs**
  *Additional Microcontrollers:*
  - Dual Seeed Studio XIAO ESP32-C5 nodes for parallel 2.4 GHz and 5 GHz Wi-Fi promiscuous scanning, frame injection, and BLE auditing.
  - Optional expansion modules: NRF24, CC1101, and PN532.
- **Current Peripherals & Pin Discipline:**
  - **GNSS:** ATGM336H via hardware UART.
  - **Alerts** Passive Piezo Buzzer
  - **Storage:** SPI microSD card for PCAP, WiGLE CSV, and audit logs. **Llittle Pig**
  - **Display** .98 inch oled (yellow/blue) **little Pig**
- **Upgrades for the future**
  - **Display / UI:** 4.0-inch ST7796S SPI touchscreen (or headless serial/WebUI fallback). **Big Pig**
    -**Display Features:**
      -**Touch** XPT2046 SPI TFT Touch **Big Pig**
  - Never hardcode or reassign GPIO pins without checking `platformio.ini` and project pin definition headers (`include/pins.h` or equivalent) first.

## Inter-MCU Communication & Bus Sharing **Big Pig**
- Respect SPI bus sharing (e.g., microSD vs. display/radio peripherals): always assert/release CS lines cleanly and guard shared SPI transactions with a FreeRTOS mutex.
- Keep UART framing between master and coprocessor nodes deterministic (length-prefixed binary packets or bounded checksummed frames) so high-rate 2.4 GHz / 5 GHz scan bursts do not desynchronize serial parsers.

## ISR, Memory & FreeRTOS Rules (Strict)
- **Zero Blocking Work in Radio Callbacks:** Wi-Fi promiscuous RX (`wifi_promiscuous_cb_t`) and BLE scan callbacks run in high-priority driver/ISR contexts:
  - NEVER call SD/flash file I/O, `Serial.print` / `ESP_LOG*`, blocking mutexes, or `malloc` / `new` / Arduino `String` inside RX callbacks.
  - Extract only the required header/payload slice and push it into a pre-allocated lock-free ring buffer or `xQueueSendFromISR` / zero-timeout FreeRTOS queue.
- **Heap & Fragmentation Prevention:**
  - Use fixed-size structs, static circular buffers, and bounded `memcpy` / `snprintf` calls in capture loops.
  - Avoid dynamic `String` concatenation in long-running scan or logging tasks.
- **Radio State & Channel Hopping Discipline:**
  - Channel hopping must be governed by an explicit state machine (`SCAN_HOPPING`, `TARGET_LOCKED_PMKID`, `TARGET_LOCKED_EAPOL`, `PROBE_ACTIVE`).
  - Whenever an active capture pauses channel hopping to lock onto a target BSSID's channel, store the lock timestamp and automatically resume normal hopping once the target artifact is captured or the lock timeout expires.