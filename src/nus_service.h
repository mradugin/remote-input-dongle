#ifndef NUS_SERVICE_H
#define NUS_SERVICE_H

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <vector>

class LED;
class USBCDC;

class NusRxCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusRxCallbacks(USBCDC& usbSerial, LED& statusLed): usbSerial_(usbSerial), statusLed_(statusLed) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override;
private:
    USBCDC& usbSerial_;
    LED& statusLed_;
};

class NusTxCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusTxCallbacks(USBCDC& usbSerial, LED& statusLed): 
        usbSerial_(usbSerial), statusLed_(statusLed) {}
    
    void onSubscribe(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo, uint16_t subValue) override;
    void setSubscribed(bool subscribed) { isSubscribed_ = subscribed; }
    bool isSubscribed() const { return isSubscribed_; }
    
private:
    USBCDC& usbSerial_;
    LED& statusLed_;
    bool isSubscribed_ {false};
};

// Nordic UART Service
class NusService {
public:
    NusService(USBCDC& usbSerial, LED& statusLed);
    ~NusService();
    
    void setup(NimBLEServer* server);
    void loop();
    
    NusTxCallbacks* getTxCallbacks() const { return nusTxCallbacks_; }
    NimBLECharacteristic* getTxCharacteristic() const { return nusTxCharacteristic_; }

    static void advertise(NimBLEAdvertising* advertising);
private:
    static constexpr const char* NusServiceUuid {"6E400001-B5A3-F393-E0A9-E50E24DCCA9E"};
    static constexpr const char* NusRxCharUuid  {"6E400002-B5A3-F393-E0A9-E50E24DCCA9E"};
    static constexpr const char* NusTxCharUuid  {"6E400003-B5A3-F393-E0A9-E50E24DCCA9E"};

    USBCDC& usbSerial_;
    LED& statusLed_;
    
    NusRxCallbacks* nusRxCallbacks_;
    NusTxCallbacks* nusTxCallbacks_;
    NimBLECharacteristic* nusTxCharacteristic_;
    
    static constexpr size_t SerialBufferSize {256};
    uint8_t serialBuffer_[SerialBufferSize];
    size_t serialBufferIndex_;
    
    void handleSerialData();
};

#endif // NUS_SERVICE_H 