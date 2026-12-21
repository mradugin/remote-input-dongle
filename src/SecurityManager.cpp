#include "SecurityManager.h"
#include "Log.h"
#include "USBHIDKeyboard.h"
#include <Preferences.h>
#include <esp_app_desc.h>

static constexpr const char* PrefsNamespace {"security"};
static constexpr const char* PrefsFirmwareKey {"gatt_fw"};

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
    checkFirmwareChanged();
}

void SecurityManager::loop() {
    pairingConfirmation_.loop();
    if (serverCallbacks_->serviceChangedSent_.exchange(false)) {
        saveFirmwareId();
    }
}

void SecurityManager::checkFirmwareChanged() {
    char sha[17];
    esp_app_get_elf_sha256(sha, sizeof(sha));
    firmwareId_ = sha;

    Preferences prefs;
    prefs.begin(PrefsNamespace, true);
    const String saved = prefs.getString(PrefsFirmwareKey, "");
    prefs.end();

    if (saved != firmwareId_) {
        Log::out().printf("New firmware %s (was %s): will send Service Changed\n", sha, saved.c_str());
        serverCallbacks_->serviceChangedPending_ = true;
    }
}

void SecurityManager::saveFirmwareId() {
    Preferences prefs;
    prefs.begin(PrefsNamespace, false);
    prefs.putString(PrefsFirmwareKey, firmwareId_);
    prefs.end();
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

void SecurityManager::PairingConfirmation::request(const NimBLEConnInfo& connInfo, uint32_t pin) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (isPairingRequested_ && connInfo_) {
        // A previous request is still pending (e.g. another peer): reject it first
        NimBLEDevice::injectConfirmPasskey(*connInfo_, false);
    }
    connInfo_ = connInfo;
    pin_ = pin;
    pairingRequestTime_ = millis();
    isPairingRequested_ = true;
    isPinWritten_ = false;
    isCancelled_ = false;
    statusLed_.setMode(LedPairingMode);
}

void SecurityManager::PairingConfirmation::cancel(uint16_t connHandle) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (isPairingRequested_ && connInfo_ && connInfo_->getConnHandle() == connHandle) {
        isCancelled_ = true;
    }
}

void SecurityManager::PairingConfirmation::loop() {
    uint32_t pinToWrite = 0;
    bool timedOut = false;
    bool cancelled = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!isPairingRequested_) {
            return;
        }
        if (!isPinWritten_) {
            pinToWrite = pin_;
            isPinWritten_ = true;
        }
        cancelled = isCancelled_;
        timedOut = millis() - pairingRequestTime_ > PAIRING_REQUEST_TIMEOUT;
    }

    // Keyboard output happens outside the lock so the NimBLE host task is never blocked by it
    if (pinToWrite != 0 && !cancelled) {
        writePin(pinToWrite);
    }

    if (cancelled) {
        Log::out().println("Pairing cancelled, peer disconnected");
        complete(false);
    } else if (timedOut) {
        Log::out().println("Pairing request timeout");
        complete(false);
    } else if (confirmButton_.pressed()) {
        complete(true);
    }
}

void SecurityManager::PairingConfirmation::complete(bool confirmed) {
    erasePin();

    std::optional<NimBLEConnInfo> connInfo;
    bool cancelled;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!isPairingRequested_) {
            return;
        }
        connInfo = connInfo_;
        connInfo_.reset();
        cancelled = isCancelled_;
        isPairingRequested_ = false;
    }

    if (!cancelled && connInfo) {
        NimBLEDevice::injectConfirmPasskey(*connInfo, confirmed);
    }
    Log::out().println(confirmed ? "Pairing confirmed" : "Pairing rejected");
    statusLed_.setMode(confirmed ? LedPairingConfirmedMode : LedPairingRejectedMode);
}

void SecurityManager::PairingConfirmation::writePin(uint32_t pin) {
    String pin_str = String("Pairing PIN: ") + String(pin);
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
    Log::out().println("Device connected");

    const uint16_t connHandle = connInfo.getConnHandle();
    Log::out().printf("Connection interval %.2f ms\n", connInfo.getConnInterval() * 1.25f);

    // Throughput: short connection interval and LE Data Length Extension (251-byte
    // link-layer packets instead of 27); 2M PHY is requested after authentication, since
    // only one link-layer procedure can run at a time. The central decides; these are requests.
    // Interval 15-30 ms: Apple's accessory guidelines require min >= 15 ms and
    // max >= min + 15 ms, and macOS/iOS reject requests outside them.
    server->updateConnParams(connHandle, 12, 12, 0, 500);
    server->setDataLen(connHandle, 251);

    NimBLEDevice::startSecurity(connInfo.getConnHandle());
}

void SecurityManager::ServerCallbacks::onDisconnect(NimBLEServer* server, NimBLEConnInfo& connInfo, int reason) {
    Log::out().println("Device disconnected");

    pairingConfirmation_.cancel(connInfo.getConnHandle());

    statusLed_.setMode(LedAdvertisingMode);
    server->getAdvertising()->start();
}

void SecurityManager::ServerCallbacks::onConfirmPassKey(NimBLEConnInfo& connInfo, uint32_t pin) {
    Log::out().println("Confirm passkey");
    // Answered later from loop() via injectConfirmPasskey(); never block the NimBLE host task here
    pairingConfirmation_.request(connInfo, pin);
}

void SecurityManager::ServerCallbacks::onAuthenticationComplete(NimBLEConnInfo& connInfo) {
    Log::out().println("Authentication complete");
    Log::out().print("Bonded: ");
    Log::out().println(connInfo.isBonded());
    Log::out().print("Authenticated: ");
    Log::out().println(connInfo.isAuthenticated());
    Log::out().print("Encrypted: ");
    Log::out().println(connInfo.isEncrypted());

    if (!connInfo.isBonded() || !connInfo.isAuthenticated() || !connInfo.isEncrypted()) {
        Log::out().println("Authentication failed");
        server_->disconnect(connInfo);
    } else {
        statusLed_.setMode(LedConnectedMode);
        server_->updatePhy(connInfo.getConnHandle(), BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK,
            BLE_GAP_LE_PHY_CODED_ANY);
        if (serviceChangedPending_.exchange(false)) {
            // Only queues the indication; NVS is written from loop()
            server_->sendServiceChangedIndication();
            serviceChangedSent_ = true;
            Log::out().println("Sent Service Changed");
        }
    }
}

void SecurityManager::ServerCallbacks::onConnParamsUpdate(NimBLEConnInfo& connInfo) {
    Log::out().printf("Connection interval %.2f ms, latency %u, timeout %u ms\n",
        connInfo.getConnInterval() * 1.25f, connInfo.getConnLatency(), connInfo.getConnTimeout() * 10);
}

void SecurityManager::ServerCallbacks::onPhyUpdate(NimBLEConnInfo& connInfo, uint8_t txPhy, uint8_t rxPhy) {
    Log::out().printf("PHY tx %uM rx %uM\n", txPhy, rxPhy);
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