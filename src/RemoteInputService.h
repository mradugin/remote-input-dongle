#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <atomic>
#include <vector>

#include "USBHIDKeyboard.h"
#include "USBHIDMouse.h"

class LED;
class RemoteInputService;

class KeyboardCallbacks: public NimBLECharacteristicCallbacks {
public:
    explicit KeyboardCallbacks(RemoteInputService& service): service_(service) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override;

    RemoteInputService& service_;
};

class MouseCallbacks: public NimBLECharacteristicCallbacks {
public:
    explicit MouseCallbacks(RemoteInputService& service): service_(service) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override;

    RemoteInputService& service_;
};

// Status callback - used for checking status of secure pairing
class StatusCallbacks: public NimBLECharacteristicCallbacks {
public:
    void onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) override;
};

// BLE keyboard / mouse characteristics -> USB HID.
//
// Threading: the NimBLE host task only validates writes and queues them (never blocks);
// loop() sends the USB HID reports. Sending waits for the USB host to take each report
// (up to 100 ms), which must not happen in the host task: a blocked host task stalls
// NimBLE and can end in an interrupt watchdog reset.
class HidStatsCallbacks: public NimBLECharacteristicCallbacks {
public:
    explicit HidStatsCallbacks(RemoteInputService& service): service_(service) {}
private:
    void onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) override;

    RemoteInputService& service_;
};

class RemoteInputService {
public:
    RemoteInputService(USBHIDKeyboard& keyboard, USBHIDMouse& mouse, LED& statusLed);
    ~RemoteInputService();

    void setup(NimBLEServer* server);
    // Call from the Arduino loop task.
    void loop();

    static void advertise(NimBLEAdvertising* advertising);

    enum class EventType: uint8_t { Keyboard, Mouse };
    // Called from the NimBLE host task. Returns false if the queue is full (event dropped).
    bool enqueue(EventType type, const uint8_t* data, size_t length);

    // Largest event: keyboard modifiers + 6 keys
    static constexpr size_t MaxEventSize {7};

    // Counters since boot, as read through the HID stats characteristic
    struct Stats {
        uint32_t keyboardEvents;    // accepted keyboard events
        uint32_t mouseEvents;       // accepted mouse events
        uint32_t droppedEvents;     // events dropped because the queue was full
    };
    Stats getStats() const;

private:
    static constexpr const char* RemoteInputServiceUuid {"aa8713fe-6f22-4820-9edd-e8462b0762ea"};
    static constexpr const char* KeyboardCharUuid       {"9eeba577-04b8-4dc6-aeef-a9ac12eddb68"};
    static constexpr const char* MouseCharUuid          {"9eeba577-04b8-4dc6-aeef-a9ac12eddb69"};
    static constexpr const char* StatusCharUuid         {"9eeba577-04b8-4dc6-aeef-a9ac12eddb6a"};
    static constexpr const char* HidStatsCharUuid       {"9eeba577-04b8-4dc6-aeef-a9ac12eddb6b"};

    // Enough for a burst of mouse moves while the USB host is slow to poll
    static constexpr size_t QueueLength {64};

    struct Event {
        EventType type;
        uint8_t length;
        uint8_t data[MaxEventSize];
    };

    void sendKeyboard(const Event& event);
    void sendMouse(const Event& event);

    USBHIDKeyboard& keyboard_;
    USBHIDMouse& mouse_;
    LED& statusLed_;

    QueueHandle_t queue_ {nullptr};
    std::atomic<uint32_t> keyboardEvents_ {0};
    std::atomic<uint32_t> mouseEvents_ {0};
    std::atomic<uint32_t> droppedEvents_ {0};
    uint32_t reportedDropped_ {0};  // loop task only

    KeyboardCallbacks* keyboardCallbacks_ {nullptr};
    MouseCallbacks* mouseCallbacks_ {nullptr};
    StatusCallbacks* statusCallbacks_ {nullptr};
    HidStatsCallbacks* hidStatsCallbacks_ {nullptr};
};
