#pragma once

#include <mutex>
#include <condition_variable>
#include <Bounce2.h>
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include "led.h"
#include "usb_compat.h"
#include "led_config.h"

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
    class PairingConfirmation {
    public:
        const unsigned long PAIRING_REQUEST_TIMEOUT = 30000;

        PairingConfirmation(Bounce2::Button& confirmButton, LED& statusLed, USBHIDKeyboard& keyboard);

        bool waitForConfirmation(uint32_t pin);
        void loop();

    private:
        void complete(bool confirmed);
        void writePin();
        void erasePin();

        std::mutex mutex_;
        std::condition_variable cv_;
        bool isPairingRequested_{false};
        bool isPairingConfirmed_{false};
        unsigned long pairingRequestTime_{0};
        uint32_t pin_{0};
        size_t pinStringLength_{0};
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

        LED& statusLed_;
        PairingConfirmation& pairingConfirmation_;
        NimBLEServer* server_;
    };

    void setupSecurity(NimBLEServer* server);

    Bounce2::Button& confirmButton_;
    LED& statusLed_;
    USBHIDKeyboard& keyboard_;
    PairingConfirmation pairingConfirmation_;
    ServerCallbacks* serverCallbacks_;
}; 