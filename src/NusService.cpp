#include "NusService.h"
#include "Led.h"
#include "UsbCompat.h"
#include "LedConfig.h"

void NusRxCallbacks::onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) {
    std::vector<uint8_t> value = pCharacteristic->getValue();
    if (!value.empty()) {
        statusLed_.setVolatileColor(LedNusRxColor);
        stream_.write(value.data(), value.size());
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

NusService::NusService(Stream& stream, LED& statusLed) 
    : stream_(stream), statusLed_(statusLed), 
      nusRxCallbacks_(nullptr), nusTxCallbacks_(nullptr), nusTxCharacteristic_(nullptr) {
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
    nusRxCallbacks_ = new NusRxCallbacks(stream_, statusLed_);
    nusRxCharacteristic->setCallbacks(nusRxCallbacks_);
    
    nusTxCharacteristic_ = nusService->createCharacteristic(
        NusTxCharUuid,
        NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC
    );
    nusTxCallbacks_ = new NusTxCallbacks(stream_, statusLed_);
    nusTxCharacteristic_->setCallbacks(nusTxCallbacks_);
    
    nusService->start();
    
    Serial.println("NUS Service initialized");
}

void NusService::loop() {
    handleSerialData();
}

void NusService::handleSerialData() {
    if (nusTxCallbacks_ && nusTxCallbacks_->isSubscribed()) {
        statusLed_.setVolatileColor(LedNusTxColor);
        size_t count = stream_.readBytes(serialBuffer_, serialBufferSize_);
        if (count > 0) {
            if (nusTxCharacteristic_) {
                int tries = 0;
                while (!nusTxCharacteristic_->notify(serialBuffer_, count) && tries < 10) {
                    delay(1);
                    tries++;
                }
                Serial.print("NUS TX: ");
                Serial.print(count);
                Serial.println(" bytes");
            }
       }
    }
} 