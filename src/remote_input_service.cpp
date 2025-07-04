#include "remote_input_service.h"
#include "led.h"
#include "usb_compat.h"
#include "led_config.h"

void KeyboardCallbacks::onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) {
    std::vector<uint8_t> value = pCharacteristic->getValue();

    if (value.size() >= 2 && value.size() <= 1 + MaxKeysInReport) {
        statusLed_.setVolatileColor(LedKeyboardEventColor);
        // Format: modifiers, key1 [, key2, key3, key4, key5, key6]
        KeyReport report;
        memset(&report, 0, sizeof(report));
        report.modifiers = value[0];

        const auto keysSize = value.size() - 1;
        for (int i = 0; i < keysSize; i++) {
            report.keys[i] = value[i + 1];
        }

        Serial.print("Keyboard event: ");
        Serial.print(report.modifiers);
        for (int i = 0; i < keysSize; i++) {
            Serial.print(", ");
            Serial.print(report.keys[i]);
        }
        Serial.println();

        keyboard_.sendReport(&report);
    }
}

void MouseCallbacks::onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) {
    std::vector<uint8_t> value = pCharacteristic->getValue();

    if (value.size() >= 3 && value.size() <= 5) {
        statusLed_.setVolatileColor(LedMouseEventColor);
        // Format: buttons, x, y, wheel, pan
        uint8_t buttons = value[0];
        int8_t x = value[1];
        int8_t y = value[2];
        int8_t wheel = (value.size() > 3) ? value[3] : 0;
        int8_t pan = (value.size() > 4) ? value[4] : 0;
        Serial.print("Mouse event: ");
        Serial.print(buttons);
        Serial.print(", ");
        Serial.print(x);
        Serial.print(", ");
        Serial.print(y);
        Serial.print(", ");
        Serial.print(wheel);
        Serial.print(", ");
        Serial.println(pan);

        mouse_.move(x, y, wheel, pan);
        if (buttons != 0) {
            mouse_.press(buttons);
        } else {
            mouse_.release();
        }
    }
}

void StatusCallbacks::onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) {
    uint8_t status = 1;
    pCharacteristic->setValue(&status, sizeof(status));
}

RemoteInputService::RemoteInputService(USBHIDKeyboard& keyboard, USBHIDMouse& mouse, LED& statusLed)
    : keyboard_(keyboard), mouse_(mouse), statusLed_(statusLed),
      keyboardCallbacks_(nullptr), mouseCallbacks_(nullptr), statusCallbacks_(nullptr) {
}

RemoteInputService::~RemoteInputService() {
    if (keyboardCallbacks_) {
        delete keyboardCallbacks_;
    }
    if (mouseCallbacks_) {
        delete mouseCallbacks_;
    }
    if (statusCallbacks_) {
        delete statusCallbacks_;
    }
}

void RemoteInputService::advertise(NimBLEAdvertising* advertising) {
    advertising->addServiceUUID(RemoteInputServiceUuid);
}

void RemoteInputService::setup(NimBLEServer* server) {
    auto service = server->createService(RemoteInputServiceUuid);
    
    auto keyboardCharacteristic = service->createCharacteristic(
        KeyboardCharUuid,
        NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    keyboardCallbacks_ = new KeyboardCallbacks(statusLed_, keyboard_);
    keyboardCharacteristic->setCallbacks(keyboardCallbacks_);
    
    auto mouseCharacteristic = service->createCharacteristic(
        MouseCharUuid,
        NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    mouseCallbacks_ = new MouseCallbacks(statusLed_, mouse_);
    mouseCharacteristic->setCallbacks(mouseCallbacks_);
    
    auto statusCharacteristic = service->createCharacteristic(
        StatusCharUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC
    );
    statusCallbacks_ = new StatusCallbacks();
    statusCharacteristic->setCallbacks(statusCallbacks_);
    
    service->start();
    
    Serial.println("Remote Input Service initialized");
} 