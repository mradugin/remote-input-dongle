#include "security_manager.h"

SecurityManager::SecurityManager(Bounce2::Button& confirmButton, LED& statusLed, USBHIDKeyboard& keyboard)
    : confirmButton_(confirmButton), statusLed_(statusLed), keyboard_(keyboard),
      pairingConfirmation_(confirmButton, statusLed, keyboard), serverCallbacks_(nullptr) {
}

SecurityManager::~SecurityManager() {
    if (serverCallbacks_) {
        delete serverCallbacks_;
    }
}

void SecurityManager::setup(NimBLEServer* server) {
    setupSecurity(server);
}

void SecurityManager::loop() {
    pairingConfirmation_.loop();
}

void SecurityManager::setupSecurity(NimBLEServer* server) {
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_KEYBOARD_DISPLAY);
    NimBLEDevice::setSecurityAuth(true, true, true);

    serverCallbacks_ = new ServerCallbacks(statusLed_, pairingConfirmation_, server);
    server->setCallbacks(serverCallbacks_);
}

SecurityManager::PairingConfirmation::PairingConfirmation(Bounce2::Button& confirmButton, LED& statusLed, USBHIDKeyboard& keyboard)
    : confirmButton_(confirmButton), statusLed_(statusLed), keyboard_(keyboard) {
}

bool SecurityManager::PairingConfirmation::waitForConfirmation(uint32_t pin) {
    std::unique_lock<std::mutex> lock(mutex_);
    pairingRequestTime_ = millis();
    isPairingRequested_ = true;
    pin_ = pin;
    statusLed_.setMode(LedPairingMode);
    cv_.wait(lock, [this] { return !isPairingRequested_; });
    bool result = isPairingConfirmed_;
    isPairingConfirmed_ = false;
    return result;
}

void SecurityManager::PairingConfirmation::loop() {
    if (std::unique_lock<std::mutex> lock(mutex_); isPairingRequested_) {
        if (pin_ != 0) {
            writePin();
            pin_ = 0;
        }
        if (millis() - pairingRequestTime_ > PAIRING_REQUEST_TIMEOUT) {
            lock.unlock();
            Serial.println("Pairing request timeout");
            complete(false);
        }
        else {
            lock.unlock();
            if (confirmButton_.pressed()) {
                complete(true);
            }
        }
    }
}

void SecurityManager::PairingConfirmation::complete(bool confirmed) {
    erasePin();
    isPairingConfirmed_ = confirmed;
    isPairingRequested_ = false;
    cv_.notify_all();
    Serial.println(confirmed ? "Pairing confirmed" : "Pairing rejected");
    statusLed_.setMode(confirmed ? LedPairingConfirmedMode : LedPairingRejectedMode);
}

void SecurityManager::PairingConfirmation::writePin() {
    String pin_str = String("Pairing PIN: ") + String(pin_);
    pinStringLength_ = pin_str.length();
    keyboard_.releaseAll();
    keyboard_.write((uint8_t*)pin_str.c_str(), pinStringLength_);
}

void SecurityManager::PairingConfirmation::erasePin() {
    const uint8_t BackspaceKey = 0x08;
    for (int i = 0; i < pinStringLength_; i++) {
        keyboard_.write(BackspaceKey);
    }
    pinStringLength_ = 0;
}

SecurityManager::ServerCallbacks::ServerCallbacks(LED& statusLed, PairingConfirmation& pairingConfirmation, NimBLEServer* server)
    : statusLed_(statusLed), pairingConfirmation_(pairingConfirmation), server_(server) {
}

void SecurityManager::ServerCallbacks::onConnect(NimBLEServer* server, NimBLEConnInfo& connInfo) {
    Serial.println("Device connected");

    // Update connection parameters for better performance
    server->updateConnParams(connInfo.getConnHandle(), 6, 7, 0, 500);

    NimBLEDevice::startSecurity(connInfo.getConnHandle());
}

void SecurityManager::ServerCallbacks::onDisconnect(NimBLEServer* server, NimBLEConnInfo& connInfo, int reason) {
    Serial.println("Device disconnected");

    statusLed_.setMode(LedAdvertisingMode);
    server->getAdvertising()->start();
}

void SecurityManager::ServerCallbacks::onConfirmPassKey(NimBLEConnInfo& connInfo, uint32_t pin) {
    Serial.println("Confirm passkey");
    bool result = pairingConfirmation_.waitForConfirmation(pin);
    Serial.print("Confirm passkey result: ");
    Serial.println(result);
    NimBLEDevice::injectConfirmPasskey(connInfo, result);
}

void SecurityManager::ServerCallbacks::onAuthenticationComplete(NimBLEConnInfo& connInfo) {
    Serial.println("Authentication complete");
    Serial.print("Bonded: ");
    Serial.println(connInfo.isBonded());
    Serial.print("Authenticated: ");
    Serial.println(connInfo.isAuthenticated());
    Serial.print("Encrypted: ");
    Serial.println(connInfo.isEncrypted());

    if (!connInfo.isBonded() || !connInfo.isAuthenticated() || !connInfo.isEncrypted()) {
        Serial.println("Authentication failed");
        server_->disconnect(connInfo);
    } else {
        statusLed_.setMode(LedConnectedMode);
    }
}

// Device serial number generation
String SecurityManager::getDeviceSerialNumber() {
    uint64_t chipid = ESP.getEfuseMac(); // Get chip ID from eFuse
    auto serialNumber = String(chipid % 10000);
    while (serialNumber.length() < 4) {
        serialNumber = "0" + serialNumber;
    }
    return serialNumber;
} 