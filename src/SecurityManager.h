#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <Bounce2.h>
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include "Led.h"
#include "LedConfig.h"

class LED;
class USBHIDKeyboard;
class NimBLEServer;

class SecurityManager {
public:
    SecurityManager(Bounce2::Button& confirmButton, LED& statusLed, USBHIDKeyboard& keyboard);
    ~SecurityManager();

    void setup(NimBLEServer* server);
    void loop();
    
    static String getDeviceSerialNumber();

private:
    // Numeric-comparison pairing confirmed with the boot button.
    // request()/cancel() are called from the NimBLE host task and return immediately;
    // loop() (Arduino loop task) types the PIN, waits for the button or timeout and
    // answers the pairing request via NimBLEDevice::injectConfirmPasskey().
    class PairingConfirmation {
    public:
        // Below the 30 s SMP protocol timeout, so the answer still reaches the peer
        static constexpr unsigned long PAIRING_REQUEST_TIMEOUT = 25000;

        PairingConfirmation(Bounce2::Button& confirmButton, LED& statusLed, USBHIDKeyboard& keyboard);

        void request(const NimBLEConnInfo& connInfo, uint32_t pin);
        void cancel(uint16_t connHandle);
        void loop();

    private:
        void complete(bool confirmed);
        void writePin(uint32_t pin);
        void erasePin();

        std::mutex mutex_;
        bool isPairingRequested_{false};
        bool isPinWritten_{false};
        bool isCancelled_{false};
        std::optional<NimBLEConnInfo> connInfo_;   // NimBLEConnInfo is not default-constructible
        unsigned long pairingRequestTime_{0};
        uint32_t pin_{0};
        size_t pinStringLength_{0};    // loop task only
        Bounce2::Button& confirmButton_;
        LED& statusLed_;
        USBHIDKeyboard& keyboard_;
    };

    class ServerCallbacks: public NimBLEServerCallbacks {
    public:
        ServerCallbacks(LED& statusLed, PairingConfirmation& pairingConfirmation, NimBLEServer* server);

    private:
        void onConnect(NimBLEServer* server, NimBLEConnInfo& connInfo) override;
        void onDisconnect(NimBLEServer* server, NimBLEConnInfo& connInfo, int reason) override;
        void onConfirmPassKey(NimBLEConnInfo& connInfo, uint32_t pin) override;
        void onAuthenticationComplete(NimBLEConnInfo& connInfo) override;
        void onConnParamsUpdate(NimBLEConnInfo& connInfo) override;
        void onPhyUpdate(NimBLEConnInfo& connInfo, uint8_t txPhy, uint8_t rxPhy) override;

        LED& statusLed_;
        PairingConfirmation& pairingConfirmation_;
        NimBLEServer* server_;

    public:
        // Set at boot when this firmware has not told a peer about its GATT table yet
        std::atomic<bool> serviceChangedPending_ {false};
        // Set from the NimBLE host task once the indication was sent; loop() persists it
        std::atomic<bool> serviceChangedSent_ {false};
    };

    // Bonded centrals (macOS, iOS) cache the GATT table. After flashing firmware whose
    // services differ, they keep using the stale table and new characteristics are invisible.
    // So the first time a new firmware build (by ELF SHA-256) has an authenticated peer,
    // it sends a Service Changed indication, which makes the peer rediscover.
    void checkFirmwareChanged();
    void saveFirmwareId();
    String firmwareId_;

    void setupSecurity(NimBLEServer* server);

    Bounce2::Button& confirmButton_;
    LED& statusLed_;
    USBHIDKeyboard& keyboard_;
    PairingConfirmation pairingConfirmation_;
    ServerCallbacks* serverCallbacks_;
}; 