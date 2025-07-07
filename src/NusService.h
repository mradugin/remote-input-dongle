#pragma once

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <vector>

class LED;
class Stream;

class NusRxCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusRxCallbacks(Stream& stream, LED& statusLed): stream_(stream), statusLed_(statusLed) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override;
private:
    Stream& stream_;
    LED& statusLed_;
};

class NusTxCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusTxCallbacks(Stream& stream, LED& statusLed): 
        stream_(stream), statusLed_(statusLed) {}
    
    void onSubscribe(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo, uint16_t subValue) override;
    void setSubscribed(bool subscribed) { isSubscribed_ = subscribed; }
    bool isSubscribed() const { return isSubscribed_; }
    
private:
    Stream& stream_;
    LED& statusLed_;
    bool isSubscribed_ {false};
};

// Nordic UART Service
class NusService {
public:
    NusService(Stream& stream, LED& statusLed);
    ~NusService();
    
    void setup(NimBLEServer* server);
    void loop();

    static void advertise(NimBLEAdvertising* advertising);

    void setBufferSize(size_t size) { serialBufferSize_ = min(size, MaxSerialBufferSize); }
private:
    static constexpr const char* NusServiceUuid {"6E400001-B5A3-F393-E0A9-E50E24DCCA9E"};
    static constexpr const char* NusRxCharUuid  {"6E400002-B5A3-F393-E0A9-E50E24DCCA9E"};
    static constexpr const char* NusTxCharUuid  {"6E400003-B5A3-F393-E0A9-E50E24DCCA9E"};

    Stream& stream_;
    LED& statusLed_;
    
    NusRxCallbacks* nusRxCallbacks_;
    NusTxCallbacks* nusTxCallbacks_;
    NimBLECharacteristic* nusTxCharacteristic_;
    
    static constexpr size_t MaxSerialBufferSize {512};
    uint8_t serialBuffer_[MaxSerialBufferSize];
    size_t serialBufferSize_ {MaxSerialBufferSize};
    
    void handleSerialData();
};

 