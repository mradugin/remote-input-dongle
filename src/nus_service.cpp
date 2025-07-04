#include "nus_service.h"
#include "led.h"
#include "usb_compat.h"
#include "led_config.h"

void NusRxCallbacks::onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) {
    std::vector<uint8_t> value = pCharacteristic->getValue();
    if (!value.empty()) {
        statusLed_.setVolatileColor(LedNusRxColor);
        usbSerial_.write(value.data(), value.size());
        Serial.print("NUS RX: ");
        Serial.print(value.size());
        Serial.println(" bytes");
    }
}

void NusTxCallbacks::onSubscribe(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo, uint16_t subValue) {
    if (subValue > 0) {
        isSubscribed_ = true;
    } else {
        isSubscribed_ = false;
    }
    Serial.print("NUS TX subscription: ");
    Serial.println(isSubscribed_ ? "subscribed" : "unsubscribed");
}

NusService::NusService(USBCDC& usbSerial, LED& statusLed) 
    : usbSerial_(usbSerial), statusLed_(statusLed), 
      nusRxCallbacks_(nullptr), nusTxCallbacks_(nullptr), nusTxCharacteristic_(nullptr),
      serialBufferIndex_(0) {
}

NusService::~NusService() {
    if (nusRxCallbacks_) {
        delete nusRxCallbacks_;
    }
    if (nusTxCallbacks_) {
        delete nusTxCallbacks_;
    }
}

void NusService::advertise(NimBLEAdvertising* advertising) {
    advertising->addServiceUUID(NusServiceUuid);
}

void NusService::setup(NimBLEServer* server) {
    auto nusService = server->createService(NusServiceUuid);
    
    auto nusRxCharacteristic = nusService->createCharacteristic(
        NusRxCharUuid,
        NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    nusRxCallbacks_ = new NusRxCallbacks(usbSerial_, statusLed_);
    nusRxCharacteristic->setCallbacks(nusRxCallbacks_);
    
    nusTxCharacteristic_ = nusService->createCharacteristic(
        NusTxCharUuid,
        NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC
    );
    nusTxCallbacks_ = new NusTxCallbacks(usbSerial_, statusLed_);
    nusTxCharacteristic_->setCallbacks(nusTxCallbacks_);
    
    nusService->start();
    
    Serial.println("NUS Service initialized");
}

void NusService::loop() {
    handleSerialData();
}

void NusService::handleSerialData() {
    if (nusTxCallbacks_ && nusTxCallbacks_->isSubscribed()) {
        while (usbSerial_.available() && serialBufferIndex_ < SerialBufferSize) {
            statusLed_.setVolatileColor(LedNusTxColor);
            int c = usbSerial_.read();
            if (c != -1) {
                serialBuffer_[serialBufferIndex_++] = (uint8_t)c;
            }
        }
        
        if (serialBufferIndex_ > 0) {
            if (nusTxCharacteristic_) {
                nusTxCharacteristic_->notify(serialBuffer_, serialBufferIndex_);
                Serial.print("NUS TX: ");
                Serial.print(serialBufferIndex_);
                Serial.println(" bytes");
            }
            serialBufferIndex_ = 0;
        }
    }
} 