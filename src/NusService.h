#pragma once
#include <atomic>
#include <mutex>
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <vector>
#include "RingBuffer.h"

class LED;
class Stream;

class UsbCdcPort;
class HardwareSerial;

class NusRxCallbacks;
class NusTxCallbacks;
class NusExtParamsCallbacks;
class NusExtStreamCallbacks;

struct SerialParams {
    // Highest baud rate verified end to end. Above it a UART sender outruns BLE (~30 KB/s
    // total) and, without RTS/CTS, the excess is dropped.
    static constexpr uint32_t MaxBaudrate {230400};

    uint32_t baudrate {115200};
    int dataBits {8};
    int parity {0};
    int stopBits {1};

    bool isValid() const;
    bool operator==(const SerialParams& other) const {
        return baudrate == other.baudrate && dataBits == other.dataBits &&
            parity == other.parity && stopBits == other.stopBits;
    }
    bool operator!=(const SerialParams& other) const { return !(*this == other); }
};

// Bridges NUS data to either the USB CDC port or the hardware UART.
//
// Threading:
//  - stream -> BLE: loop() (USB) or the UART event task (hardware) writes into txBuffer_,
//    NusService::loop() reads it. USB data is only read from TinyUSB while txBuffer_ has room,
//    so a fast USB host is slowed down (NAK) rather than losing data.
//  - BLE -> stream: NimBLE host task writes into rxBuffer_ (writeToStream), loop() writes it out.
//  - Stream switches and UART parameter changes are requested from the NimBLE host task
//    and applied in loop(), so the UART is never reconfigured while loop() is writing to it.
class StreamSelector {
public:
    enum class ActiveStream: uint8_t {
        USB = 0,
        Hardware = 1
    };

    // Baudrate UART0 uses for debug logs while USB is the active stream.
    static constexpr uint32_t LogBaudrate {115200};

    StreamSelector(UsbCdcPort& usbSerial, HardwareSerial& hardwareSerial);
    ~StreamSelector();

    // Call after Serial.begin() and USB.begin().
    void setup();
    // Call from the Arduino loop task.
    void loop();

    // Called from the NimBLE host task. Waits briefly until loop() has applied the change.
    void requestActive(ActiveStream activeStream);
    ActiveStream getActive() const { return requestedStream_; }

    // Called from the NimBLE host task. Returns false if params are invalid.
    bool requestParams(const SerialParams& params);
    SerialParams getParams() const;

    // Called from the NimBLE host task: queues data for the active stream.
    // Never blocks: drops what does not fit and returns the number of bytes queued.
    // (Blocking the host task stalls NimBLE's event queue; the BT controller then blocks
    // on it with interrupts disabled and the interrupt watchdog resets the chip.)
    size_t writeToStream(const uint8_t* data, size_t length);

    // Data received from the active stream, to be sent over BLE. Consumer: NusService::loop().
    RingBuffer& getTxBuffer() { return txBuffer_; }

    void hardwareSerialReceiveCallback();

private:
    static constexpr size_t TxBufferSize {4096};     // stream -> BLE
    static constexpr size_t RxBufferSize {8192};     // BLE -> stream
    // Max wait in the NimBLE host task for a stream switch / param change (write with response, rare)
    static constexpr uint32_t RequestTimeoutMs {50};

    void applyActive(ActiveStream activeStream);
    void beginHardwareSerial(const SerialParams& params);
    void drainToStream();
    void readFromUsb();
    void reportDrops();

    RingBuffer txBuffer_{TxBufferSize};     // stream -> BLE
    RingBuffer rxBuffer_{RxBufferSize};     // BLE -> stream

    UsbCdcPort& usbSerial_;
    HardwareSerial& hardwareSerial_;

    std::atomic<ActiveStream> activeStream_ {ActiveStream::USB};
    std::atomic<ActiveStream> requestedStream_ {ActiveStream::USB};

    mutable std::mutex paramsMutex_;
    SerialParams params_;
    SerialParams appliedParams_;    // loop task only
    std::atomic<bool> paramsPending_ {false};

    std::atomic<uint32_t> droppedFromStream_ {0};
    std::atomic<uint32_t> droppedToStream_ {0};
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

    void setup(NimBLEServer* server);

    void loop();

    static void advertise(NimBLEAdvertisementData& data);
private:
    StreamSelector& streamSelector_;

    LED& statusLed_;

    NimBLEServer* server_ {nullptr};
    NimBLEService* service_ {nullptr};
    NimBLEService* extService_ {nullptr};

    NusRxCallbacks* nusRxCallbacks_ {nullptr};
    NusTxCallbacks* nusTxCallbacks_ {nullptr};
    NimBLECharacteristic* nusTxCharacteristic_ {nullptr};

    NusExtStreamCallbacks* streamCallbacks_ {nullptr};
    NimBLECharacteristic* streamCharacteristic_ {nullptr};

    NusExtParamsCallbacks* paramsCallbacks_ {nullptr};
    NimBLECharacteristic* paramsCharacteristic_ {nullptr};

    // Max attribute value length is 512 bytes.
    static constexpr size_t MaxNotifySize {512};
    // Notifications sent per loop() call before yielding to the rest of the loop.
    static constexpr int MaxNotifiesPerLoop {4};
    uint8_t notifyBuffer_[MaxNotifySize];

    void handleSerialData();
};
