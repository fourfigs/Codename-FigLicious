#if defined(FIGLICIOUS_LITTLE_PIG)

#include "ble_web_bridge.h"

#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLESecurity.h>
#include <esp_random.h>
#include <atomic>
#include <string.h>

namespace BleWebBridge {
namespace {
constexpr char kServiceUuid[] = "34edb0a1-2764-42bd-a706-c612878dc9e1";
constexpr char kUrlUuid[] = "34edb0a2-2764-42bd-a706-c612878dc9e1";
constexpr uint8_t kPin = 1, kAuthenticated = 2, kDisconnected = 4, kAuthFailed = 8;
std::atomic<uint8_t> events{0};
std::atomic<uint32_t> shownPin{0};
BLEServer* server = nullptr;
BLECharacteristic* url = nullptr;
bool initialized = false, initializationFailed = false;
char lastUrl[48] = {};

uint32_t randomPin() {
  uint32_t value;
  do { value = esp_random(); } while (value >= 4294000000U || value % 1000000U == 123456U);
  return value % 1000000U;
}

class ServerCallbacks : public BLEServerCallbacks {
  void onDisconnect(BLEServer*) override {
    events.fetch_or(kDisconnected, std::memory_order_release);
  }
};

class SecurityCallbacks : public BLESecurityCallbacks {
  void onPassKeyNotify(uint32_t pin) override {
    shownPin.store(pin, std::memory_order_relaxed);
    events.fetch_or(kPin, std::memory_order_release);
  }
#if defined(CONFIG_NIMBLE_ENABLED)
  void onAuthenticationComplete(ble_gap_conn_desc* desc) override {
    const bool success = desc && desc->sec_state.encrypted && desc->sec_state.authenticated;
    events.fetch_or(success ? kAuthenticated : kAuthFailed, std::memory_order_release);
  }
#elif defined(CONFIG_BLUEDROID_ENABLED)
  void onAuthenticationComplete(esp_ble_auth_cmpl_t desc) override {
    events.fetch_or(desc.success ? kAuthenticated : kAuthFailed, std::memory_order_release);
  }
#endif
};

ServerCallbacks serverCallbacks;
SecurityCallbacks securityCallbacks;

bool initialize() {
  if (initialized) return true;
  if (initializationFailed) return false;
  initializationFailed = true;
  BLESecurity::setCapability(ESP_IO_CAP_OUT);
  BLESecurity::setAuthenticationMode(false, true, true);
  BLEDevice::setSecurityCallbacks(&securityCallbacks);
  server = BLEDevice::createServer();
  if (!server) return false;
  server->setCallbacks(&serverCallbacks);
  BLEService* service = server->createService(kServiceUuid);
  if (!service) return false;
  url = service->createCharacteristic(kUrlUuid, BLECharacteristic::PROPERTY_READ |
                                                  BLECharacteristic::PROPERTY_READ_AUTHEN);
  if (!url) return false;
#if defined(CONFIG_BLUEDROID_ENABLED)
  url->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
#endif
  url->setValue("");
  if (!service->start()) return false;
  BLEAdvertising* advertising = BLEDevice::getAdvertising();
  if (!advertising) return false;
  advertising->addServiceUUID(kServiceUuid);
  advertising->setScanResponse(true);
  initialized = true;
  initializationFailed = false;
  return true;
}
}

bool enable(AppState& state) {
  if (!state.bleAvailable || state.headless || !initialize()) return false;
  BLESecurity::setPassKey(true, randomPin());
  events.store(0, std::memory_order_release);
  url->setValue(state.webUrl);
  strlcpy(lastUrl, state.webUrl, sizeof(lastUrl));
  if (!BLEDevice::getAdvertising()->start()) return false;
  state.bluetoothEnabled = true;
  state.bluetoothConnected = state.bluetoothPinVisible = false;
  return true;
}

bool disable(AppState& state) {
  if (!state.bluetoothEnabled) return true;
  const bool stopped = BLEDevice::getAdvertising()->stop();
  bool disconnected = true;
  if (server->getConnectedCount()) {
#if defined(CONFIG_NIMBLE_ENABLED)
    disconnected = server->disconnect(server->getConnId()) == 0;
#else
    server->disconnect(server->getConnId());
#endif
  }
  if (!stopped || !disconnected) return false;
  state.bluetoothEnabled = state.bluetoothConnected = state.bluetoothPinVisible = false;
  events.store(0, std::memory_order_release);
  return true;
}

void poll(AppState& state) {
  const uint8_t pending = events.exchange(0, std::memory_order_acquire);
  if (!state.bluetoothEnabled) return;
  if (strcmp(lastUrl, state.webUrl)) {
    url->setValue(state.webUrl);
    strlcpy(lastUrl, state.webUrl, sizeof(lastUrl));
  }
  if (pending & kPin) {
    state.bluetoothPasskey = shownPin.load(std::memory_order_relaxed);
    state.bluetoothPinVisible = true;
  }
  if (pending & (kAuthenticated | kAuthFailed)) {
    state.bluetoothPinVisible = false;
    state.bluetoothConnected = (pending & kAuthenticated) && !(pending & kAuthFailed);
    if (pending & kAuthFailed) Serial.println("BLE pairing failed");
  }
  if (pending & kDisconnected) {
    state.bluetoothConnected = state.bluetoothPinVisible = false;
    BLESecurity::setPassKey(true, randomPin());
    if (!BLEDevice::getAdvertising()->start()) {
      state.bluetoothEnabled = false;
      Serial.println("BLE advertising could not restart");
    }
  }
}
}

#endif
