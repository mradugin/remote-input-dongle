#ifndef REMOTE_INPUT_SERVICE_H
#define REMOTE_INPUT_SERVICE_H

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <vector>

class LED;
class USBHIDKeyboard;
class USBHIDMouse;

class KeyboardCallbacks: public NimBLECharacteristicCallbacks {
public:
    KeyboardCallbacks(LED& statusLed, USBHIDKeyboard& keyboard): 
        statusLed_(statusLed), keyboard_(keyboard) {}
    
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override;

    LED& statusLed_;
    USBHIDKeyboard& keyboard_;
};

class MouseCallbacks: public NimBLECharacteristicCallbacks {
public:
    MouseCallbacks(LED& statusLed, USBHIDMouse& mouse) : statusLed_(statusLed), mouse_(mouse) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override;

    LED& statusLed_;
    USBHIDMouse& mouse_;
};

// Status callback - used for checking status of secure pairing
class StatusCallbacks: public NimBLECharacteristicCallbacks {
public:
    void onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) override;
};

class RemoteInputService {
public:
    RemoteInputService(USBHIDKeyboard& keyboard, USBHIDMouse& mouse, LED& statusLed);
    ~RemoteInputService();
    
    void setup(NimBLEServer* server);

    static void advertise(NimBLEAdvertising* advertising);
private:
    static constexpr const char* RemoteInputServiceUuid {"aa8713fe-6f22-4820-9edd-e8462b0762ea"};
    static constexpr const char* KeyboardCharUuid       {"9eeba577-04b8-4dc6-aeef-a9ac12eddb68"};
    static constexpr const char* MouseCharUuid          {"9eeba577-04b8-4dc6-aeef-a9ac12eddb69"};
    static constexpr const char* StatusCharUuid         {"9eeba577-04b8-4dc6-aeef-a9ac12eddb6a"};

    USBHIDKeyboard& keyboard_;
    USBHIDMouse& mouse_;
    LED& statusLed_;
    
    KeyboardCallbacks* keyboardCallbacks_;
    MouseCallbacks* mouseCallbacks_;
    StatusCallbacks* statusCallbacks_;
};

#endif // REMOTE_INPUT_SERVICE_H 