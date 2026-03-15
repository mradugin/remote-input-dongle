#pragma once
#include <atomic>
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <vector>
#include "RingBuffer.h"

class LED;
class Stream;

class USBCDC;
class HardwareSerial;

class NusRxCallbacks;
class NusTxCallbacks;
class NusExtParamsCallbacks;
class NusExtStreamCallbacks;

class StreamSelector {
public:
    enum class ActiveStream: uint8_t {
        USB = 0,
        Hardware = 1
    };

    StreamSelector(USBCDC& usbSerial, HardwareSerial& hardwareSerial);
    ~StreamSelector();

    void setup();

    void setActive(ActiveStream activeStream, bool force = false);
    ActiveStream getActive() const { return activeStream_; }

    void setNusTxCharacteristic(NimBLECharacteristic* nusTxCharacteristic) { nusTxCharacteristic_ = nusTxCharacteristic; }
    void setSerialBufferSize(size_t size) { 
        serialBufferSize_ = size; 
    }

    void setParams(int baudrate, int dataBits, int parity, int stopBits);

    int getBaudrate() const { return baudrate_; }
    int getDataBits() const { return dataBits_; }
    int getParity() const { return parity_; }
    int getStopBits() const { return stopBits_; }

    Stream* getStream();

    static void usbEventCallback(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data);
    void hardwareSerialReceiveCallback();

    RingBuffer& getTxBuffer() { return txBuffer_; }
private:
    static constexpr size_t RingBufferSize {2048};
    RingBuffer txBuffer_{RingBufferSize};

    USBCDC& usbSerial_;
    HardwareSerial& hardwareSerial_;
    NimBLECharacteristic* nusTxCharacteristic_ {nullptr};
    std::atomic<ActiveStream> activeStream_ {ActiveStream::USB};
    size_t serialBufferSize_ {512};
    int baudrate_   {115200};
    int dataBits_   {8};
    int parity_     {0};
    int stopBits_   {1};
};

// Nordic UART Service + Extended Service
class NusService {
public:
    static constexpr const char* NusServiceUuid         {"6E400001-B5A3-F393-E0A9-E50E24DCCA9E"};
    static constexpr const char* NusRxCharUuid          {"6E400002-B5A3-F393-E0A9-E50E24DCCA9E"};
    static constexpr const char* NusTxCharUuid          {"6E400003-B5A3-F393-E0A9-E50E24DCCA9E"};

    static constexpr const char* NusExtServiceUuid      {"6B577400-599B-496C-9B72-B08603CC3DF1"};
    static constexpr const char* NusExtStreamUuid       {"6B577401-599B-496C-9B72-B08603CC3DF1"};
    static constexpr const char* NusExtParamsUuid       {"6B577402-599B-496C-9B72-B08603CC3DF1"};

    NusService(StreamSelector& streamSelector, LED& statusLed);
    ~NusService();
    
    // Get access to ring buffer for callbacks
    RingBuffer& getRxBuffer() { return rxBuffer_; }
    
    void setup(NimBLEServer* server);

    void advertise(NimBLEAdvertising* advertising);

    void setBufferSize(size_t size) { 
        streamSelector_.setSerialBufferSize(size);
        serialBufferSize_ = min(size, MaxSerialBufferSize); 
    }

    void loop();
private:
    StreamSelector& streamSelector_;
    
    LED& statusLed_;

    NimBLEService* service_ {nullptr};
    NimBLEService* extService_ {nullptr};
    
    NusRxCallbacks* nusRxCallbacks_ {nullptr};
    NusTxCallbacks* nusTxCallbacks_ {nullptr};
    NimBLECharacteristic* nusTxCharacteristic_ {nullptr};
    
    NusExtStreamCallbacks* streamCallbacks_ {nullptr};
    NimBLECharacteristic* streamCharacteristic_ {nullptr};

    NusExtParamsCallbacks* paramsCallbacks_ {nullptr};
    NimBLECharacteristic* paramsCharacteristic_ {nullptr};

    static constexpr size_t MaxSerialBufferSize {512};
    static constexpr size_t RingBufferSize {1024};
    uint8_t serialBuffer_[MaxSerialBufferSize];
    size_t serialBufferSize_ {MaxSerialBufferSize};
    
    RingBuffer rxBuffer_;
    RingBuffer txBuffer_;

    void handleSerialData();
};
