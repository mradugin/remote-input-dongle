#include "NusService.h"
#include "Led.h"
#include "UsbCompat.h"
#include "LedConfig.h"
#include "RingBuffer.h"
#include "StringSplitIterator.h"
#include "Log.h"
#include <USBCDC.h>
#include <HardwareSerial.h>

extern esp_err_t arduino_usb_event_handler_register_with(esp_event_base_t event_base, int32_t event_id, esp_event_handler_t event_handler, void *event_handler_arg);

enum Parity {
    ParityNone,
    ParityOdd,
    ParityEven
};

static constexpr const char* parityToString(int parity) {
    switch (parity) {
        case ParityNone: return "N";
        case ParityOdd: return "O";
        case ParityEven: return "E";
    }
    return "N";
}

// Returns -1 for an unknown parity string.
static int parityFromString(const char* parity) {
    if (strcmp(parity, "N") == 0) {
        return ParityNone;
    } else if (strcmp(parity, "O") == 0) {
        return ParityOdd;
    } else if (strcmp(parity, "E") == 0) {
        return ParityEven;
    }
    return -1;
}

static constexpr uint32_t convertToSerialConfig(int dataBits, int parity, int stopBits) {
    // Base value for SerialConfig
    uint32_t config = 0x8000000;
    
    // Data bits: 5=0x10, 6=0x14, 7=0x18, 8=0x1c
    if (dataBits >= 5 && dataBits <= 8) {
        config += (dataBits - 5) * 4 + 0x10;
    } else {
        config += 0x1c; // Default to 8 bits
    }
    
    // Parity: 0=None(+0), 1=Odd(+3), 2=Even(+2)
    if (parity == ParityOdd) {
        config += 3; // ODD
    } else if (parity == ParityEven) {
        config += 2; // EVEN
    }
    // parity == 0 adds nothing (NONE, default)
    
    // Stop bits: 1=+0, 2=+0x20
    if (stopBits == 2) {
        config += 0x20;
    }
    // stopBits == 1 adds nothing (default)
    
    return config;
}

// Static assertions to validate convertToSerialConfig against SerialConfig enum values
static_assert(convertToSerialConfig(5, ParityNone, 1) == SERIAL_5N1, "5N1 mismatch");
static_assert(convertToSerialConfig(6, ParityNone, 1) == SERIAL_6N1, "6N1 mismatch");
static_assert(convertToSerialConfig(7, ParityNone, 1) == SERIAL_7N1, "7N1 mismatch");
static_assert(convertToSerialConfig(8, ParityNone, 1) == SERIAL_8N1, "8N1 mismatch");

static_assert(convertToSerialConfig(5, ParityNone, 2) == SERIAL_5N2, "5N2 mismatch");
static_assert(convertToSerialConfig(6, ParityNone, 2) == SERIAL_6N2, "6N2 mismatch");
static_assert(convertToSerialConfig(7, ParityNone, 2) == SERIAL_7N2, "7N2 mismatch");
static_assert(convertToSerialConfig(8, ParityNone, 2) == SERIAL_8N2, "8N2 mismatch");

static_assert(convertToSerialConfig(5, ParityOdd, 1) == SERIAL_5O1, "5O1 mismatch");
static_assert(convertToSerialConfig(6, ParityOdd, 1) == SERIAL_6O1, "6O1 mismatch");
static_assert(convertToSerialConfig(7, ParityOdd, 1) == SERIAL_7O1, "7O1 mismatch");
static_assert(convertToSerialConfig(8, ParityOdd, 1) == SERIAL_8O1, "8O1 mismatch");

static_assert(convertToSerialConfig(5, ParityOdd, 2) == SERIAL_5O2, "5O2 mismatch");
static_assert(convertToSerialConfig(6, ParityOdd, 2) == SERIAL_6O2, "6O2 mismatch");
static_assert(convertToSerialConfig(7, ParityOdd, 2) == SERIAL_7O2, "7O2 mismatch");
static_assert(convertToSerialConfig(8, ParityOdd, 2) == SERIAL_8O2, "8O2 mismatch");

static_assert(convertToSerialConfig(5, ParityEven, 1) == SERIAL_5E1, "5E1 mismatch");
static_assert(convertToSerialConfig(6, ParityEven, 1) == SERIAL_6E1, "6E1 mismatch");
static_assert(convertToSerialConfig(7, ParityEven, 1) == SERIAL_7E1, "7E1 mismatch");
static_assert(convertToSerialConfig(8, ParityEven, 1) == SERIAL_8E1, "8E1 mismatch");

static_assert(convertToSerialConfig(5, ParityEven, 2) == SERIAL_5E2, "5E2 mismatch");
static_assert(convertToSerialConfig(6, ParityEven, 2) == SERIAL_6E2, "6E2 mismatch");
static_assert(convertToSerialConfig(7, ParityEven, 2) == SERIAL_7E2, "7E2 mismatch");
static_assert(convertToSerialConfig(8, ParityEven, 2) == SERIAL_8E2, "8E2 mismatch");


static constexpr const char* activeStreamToString(StreamSelector::ActiveStream activeStream) {
    switch (activeStream) {
        case StreamSelector::ActiveStream::USB: return "USB";
        case StreamSelector::ActiveStream::Hardware: return "Hardware";
    }
    return "USB";
}

static bool activeStreamFromString(const char* value, StreamSelector::ActiveStream& activeStream) {
    if (strcmp(value, "USB") == 0) {
        activeStream = StreamSelector::ActiveStream::USB;
        return true;
    } else if (strcmp(value, "Hardware") == 0) {
        activeStream = StreamSelector::ActiveStream::Hardware;
        return true;
    }
    return false;
}

bool SerialParams::isValid() const {
    return baudrate > 0 && baudrate <= 5000000 &&
        dataBits >= 5 && dataBits <= 8 &&
        (parity == ParityNone || parity == ParityOdd || parity == ParityEven) &&
        (stopBits == 1 || stopBits == 2);
}

// Waits (yielding) until done() returns true or timeoutMs passes.
template<typename Done>
static bool waitFor(Done done, uint32_t timeoutMs) {
    const uint32_t start = millis();
    while (!done()) {
        if (millis() - start >= timeoutMs) {
            return false;
        }
        delay(1);
    }
    return true;
}

StreamSelector::StreamSelector(USBCDCEx& usbSerial, HardwareSerial& hardwareSerial):
    usbSerial_(usbSerial), hardwareSerial_(hardwareSerial) {
}

StreamSelector::~StreamSelector() {
}

void StreamSelector::setup() {
    usbSerial_.setTimeout(0);
    usbSerial_.begin();
    arduino_usb_event_handler_register_with(ARDUINO_USB_CDC_EVENTS, ARDUINO_USB_CDC_ANY_EVENT, &StreamSelector::usbEventCallback, this);

    hardwareSerial_.setTimeout(0);
    hardwareSerial_.onReceive(std::bind(&StreamSelector::hardwareSerialReceiveCallback, this));

    appliedParams_ = getParams();
    applyActive(requestedStream_);
}

void StreamSelector::loop() {
    // Apply requests made from the NimBLE host task
    const ActiveStream requested = requestedStream_;
    if (requested != activeStream_) {
        applyActive(requested);
    }
    if (paramsPending_) {
        const SerialParams params = getParams();
        paramsPending_ = false;
        if (params != appliedParams_) {
            appliedParams_ = params;
            if (activeStream_ == ActiveStream::Hardware) {
                beginHardwareSerial(appliedParams_);
            }
        }
    }

    drainToStream();
    reportDrops();
}

void StreamSelector::applyActive(ActiveStream activeStream) {
    // Producers check activeStream_, so after this store no new data from the old stream is queued.
    activeStream_ = activeStream;

    // Drop whatever was queued for/from the previous stream (consumer side, safe from the loop task).
    rxBuffer_.discard();
    txBuffer_.discard();

    if (activeStream == ActiveStream::Hardware) {
        Log::out().println("NUS stream: Hardware, logging on UART0 disabled");
        Log::out().flush();
        Log::setEnabled(false);
        beginHardwareSerial(appliedParams_);
    } else {
        SerialParams logParams;
        logParams.baudrate = LogBaudrate;
        beginHardwareSerial(logParams);
        Log::setEnabled(true);
        Log::out().println("NUS stream: USB");
    }
}

void StreamSelector::beginHardwareSerial(const SerialParams& params) {
    hardwareSerial_.flush();
    hardwareSerial_.begin(params.baudrate, convertToSerialConfig(params.dataBits, params.parity, params.stopBits));
    // Discard bytes received with the old settings
    hardwareSerial_.flush(false);
}

void StreamSelector::requestActive(ActiveStream activeStream) {
    requestedStream_ = activeStream;
    // Wait for loop() so that data written after the switch is not discarded with the old stream's data
    if (!waitFor([&] { return activeStream_ == activeStream; }, RequestTimeoutMs)) {
        Log::out().println("NUS stream switch: timed out waiting for loop");
    }
}

bool StreamSelector::requestParams(const SerialParams& params) {
    if (!params.isValid()) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(paramsMutex_);
        params_ = params;
    }
    paramsPending_ = true;
    if (!waitFor([&] { return !paramsPending_; }, RequestTimeoutMs)) {
        Log::out().println("NUS set params: timed out waiting for loop");
    }
    return true;
}

SerialParams StreamSelector::getParams() const {
    std::lock_guard<std::mutex> lock(paramsMutex_);
    return params_;
}

size_t StreamSelector::writeToStream(const uint8_t* data, size_t length) {
    size_t written = rxBuffer_.write(data, length);
    if (written < length) {
        droppedToStream_ += length - written;
    }
    return written;
}

void StreamSelector::drainToStream() {
    if (rxBuffer_.isEmpty()) {
        return;
    }

    size_t space;
    if (activeStream_ == ActiveStream::USB) {
        if (!usbSerial_.isOpen()) {
            // Nobody listening on the USB port: drop, like a real serial line would
            droppedToStream_ += rxBuffer_.discard();
            return;
        }
        space = usbSerial_.availableForWrite();
        if (space == 0) {
            // TinyUSB TX FIFO full: make sure a transfer is in flight. A flush can be lost
            // (e.g. endpoint busy at the time), and without another one the FIFO never drains.
            // USBCDC::write() does the same by flushing in a loop while the FIFO is full.
            usbSerial_.flush();
            return;
        }
    } else {
        space = hardwareSerial_.availableForWrite();
    }

    uint8_t buf[256];
    size_t count = rxBuffer_.peek(buf, std::min(space, sizeof(buf)));
    if (count == 0) {
        return;
    }
    size_t written = (activeStream_ == ActiveStream::USB)
        ? usbSerial_.write(buf, count)
        : hardwareSerial_.write(buf, count);
    rxBuffer_.consume(written);
}

void StreamSelector::reportDrops() {
    if (!Log::isEnabled()) {
        return;
    }
    if (uint32_t n = droppedFromStream_.exchange(0)) {
        Log::out().printf("NUS: dropped %u bytes from stream (TX buffer full)\n", n);
    }
    if (uint32_t n = droppedToStream_.exchange(0)) {
        Log::out().printf("NUS: dropped %u bytes to stream (stream not open or too slow)\n", n);
    }
    if (uint32_t n = usbRxOverflow_.exchange(0)) {
        Log::out().printf("NUS: USB RX overflow, %u bytes dropped\n", n);
    }
}

// Runs in the UART event task
void StreamSelector::hardwareSerialReceiveCallback() {
    uint8_t buf[128];
    while (hardwareSerial_.available() > 0) {
        size_t count = hardwareSerial_.read(buf, sizeof(buf));
        if (count == 0) {
            break;
        }
        // Not the active stream (e.g. echo of log output): read and drop to keep the UART buffer empty
        if (activeStream_ != ActiveStream::Hardware) {
            continue;
        }
        size_t written = txBuffer_.write(buf, count);
        if (written < count) {
            droppedFromStream_ += count - written;
        }
    }
}

// Runs in the USB event task
void StreamSelector::usbEventCallback(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    StreamSelector* self = static_cast<StreamSelector*>(arg);
    if (event_base != ARDUINO_USB_CDC_EVENTS) {
        return;
    }
    if (event_id == ARDUINO_USB_CDC_RX_EVENT) {
        uint8_t buf[64];
        size_t count;
        while ((count = self->usbSerial_.read(buf, sizeof(buf))) > 0) {
            // Not the active stream: read and drop so the CDC queue does not fill up with stale data
            if (self->activeStream_ != ActiveStream::USB) {
                continue;
            }
            size_t written = self->txBuffer_.write(buf, count);
            if (written < count) {
                self->droppedFromStream_ += count - written;
            }
        }
    }
    else if (event_id == ARDUINO_USB_CDC_RX_OVERFLOW_EVENT) {
        auto data = static_cast<arduino_usb_cdc_event_data_t*>(event_data);
        self->usbRxOverflow_ += data->rx_overflow.dropped_bytes;
    }
}

class NusRxCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusRxCallbacks(LED& statusLed, StreamSelector& streamSelector): statusLed_(statusLed), streamSelector_(streamSelector) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override {
        auto&& value = pCharacteristic->getValue();
        if (value.length() > 0) {
            statusLed_.blinkOnce(LedNusRxColor);
            streamSelector_.writeToStream(value.data(), value.length());
        }
    }

    LED& statusLed_;
    StreamSelector& streamSelector_;
};

class NusTxCallbacks: public NimBLECharacteristicCallbacks {
public:
    void onSubscribe(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo, uint16_t subValue) override
    {
        const uint16_t connHandle = connInfo.getConnHandle();
        if (subValue & 0x0001) {    // notifications enabled
            subscribedConnHandle_ = connHandle;
        } else {
            uint16_t expected = connHandle;
            subscribedConnHandle_.compare_exchange_strong(expected, BLE_HS_CONN_HANDLE_NONE);
        }
        Log::out().print("NUS TX subscription: ");
        Log::out().println((subValue & 0x0001) ? "subscribed" : "unsubscribed");
    }

    uint16_t getSubscribedConnHandle() const { return subscribedConnHandle_; }
    void clearSubscription() { subscribedConnHandle_ = BLE_HS_CONN_HANDLE_NONE; }

private:
    std::atomic<uint16_t> subscribedConnHandle_ {BLE_HS_CONN_HANDLE_NONE};
};

class NusExtStreamCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusExtStreamCallbacks(StreamSelector& streamSelector): streamSelector_(streamSelector) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override {
        String value = pCharacteristic->getValue();
        StreamSelector::ActiveStream activeStream;
        if (!activeStreamFromString(value.c_str(), activeStream)) {
            Log::out().print("NUS set stream: invalid value ");
            Log::out().println(value);
            return;
        }
        Log::out().print("NUS set stream: ");
        Log::out().println(activeStreamToString(activeStream));
        streamSelector_.requestActive(activeStream);
    }
    void onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) override {
        String value = activeStreamToString(streamSelector_.getActive());
        pCharacteristic->setValue(value);
        Log::out().print("NUS get stream: ");
        Log::out().println(value);
    }

    StreamSelector& streamSelector_;
};

class NusExtParamsCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusExtParamsCallbacks(StreamSelector& streamSelector): streamSelector_(streamSelector) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override {
        String value = pCharacteristic->getValue().c_str(); // Format: baudrate,data bits,parity,stop bits
        StringSplitIterator it(value, ",");
        String baudrate, dataBits, parity, stopBits, extra;
        Log::out().print("NUS set params: ");
        Log::out().println(value);
        if (!(it.next(baudrate) && it.next(dataBits) && it.next(parity) && it.next(stopBits)) || it.next(extra)) {
            Log::out().println("NUS set params: invalid format");
            return;
        }
        baudrate.trim(); dataBits.trim(); parity.trim(); stopBits.trim();

        SerialParams params;
        params.baudrate = baudrate.toInt() > 0 ? (uint32_t)baudrate.toInt() : 0;
        params.dataBits = dataBits.toInt();
        params.parity = parityFromString(parity.c_str());
        params.stopBits = stopBits.toInt();
        if (!streamSelector_.requestParams(params)) {
            Log::out().println("NUS set params: invalid values, ignored");
        }
    }
    void onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) override {
        const SerialParams params = streamSelector_.getParams();
        String value;
        value.concat(params.baudrate);
        value.concat(",");
        value.concat(params.dataBits);
        value.concat(",");
        value.concat(parityToString(params.parity));
        value.concat(",");
        value.concat(params.stopBits);
        Log::out().print("NUS get params: ");
        Log::out().println(value);

        pCharacteristic->setValue(value);
    }

    StreamSelector& streamSelector_;
};

NusService::NusService(StreamSelector& streamSelector, LED& statusLed)
    : streamSelector_(streamSelector), statusLed_(statusLed) {
}

NusService::~NusService() {
    delete nusRxCallbacks_;
    delete nusTxCallbacks_;
    delete streamCallbacks_;
    delete paramsCallbacks_;
}

void NusService::advertise(NimBLEAdvertising* advertising) {
    advertising->addServiceUUID(service_->getUUID());
    advertising->addServiceUUID(extService_->getUUID());
}

void NusService::setup(NimBLEServer* server) {
    server_ = server;
    service_ = server->createService(NusServiceUuid);

    auto nusRxCharacteristic = service_->createCharacteristic(
        NusRxCharUuid,
        NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    nusRxCallbacks_ = new NusRxCallbacks(statusLed_, streamSelector_);
    nusRxCharacteristic->setCallbacks(nusRxCallbacks_);

    nusTxCharacteristic_ = service_->createCharacteristic(
        NusTxCharUuid,
        NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC
    );
    nusTxCallbacks_ = new NusTxCallbacks();
    nusTxCharacteristic_->setCallbacks(nusTxCallbacks_);

    extService_ = server->createService(NusExtServiceUuid);

    streamCharacteristic_ = extService_->createCharacteristic(
        NusExtStreamUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC |
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    streamCallbacks_ = new NusExtStreamCallbacks(streamSelector_);
    streamCharacteristic_->setCallbacks(streamCallbacks_);

    paramsCharacteristic_ = extService_->createCharacteristic(
        NusExtParamsUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC |
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    paramsCallbacks_ = new NusExtParamsCallbacks(streamSelector_);
    paramsCharacteristic_->setCallbacks(paramsCallbacks_);


    Log::out().println("NUS Service initialized");
}

void NusService::loop() {
    streamSelector_.loop();
    handleSerialData();
}

void NusService::handleSerialData() {
    RingBuffer& txBuffer = streamSelector_.getTxBuffer();
    if (txBuffer.isEmpty()) {
        return;
    }

    const uint16_t connHandle = nusTxCallbacks_->getSubscribedConnHandle();
    // Negotiated ATT MTU for this connection, 0 if it is gone
    const uint16_t mtu = (connHandle != BLE_HS_CONN_HANDLE_NONE) ? server_->getPeerMTU(connHandle) : 0;
    if (mtu <= 3) {
        if (connHandle != BLE_HS_CONN_HANDLE_NONE) {
            nusTxCallbacks_->clearSubscription();
        }
        // Nobody to send to: drop, like a real serial line would
        txBuffer.discard();
        return;
    }

    const size_t chunkSize = std::min<size_t>(mtu - 3, MaxNotifySize);
    for (int i = 0; i < MaxNotifiesPerLoop && !txBuffer.isEmpty(); i++) {
        size_t count = txBuffer.peek(notifyBuffer_, chunkSize);
        if (!nusTxCharacteristic_->notify(notifyBuffer_, count, connHandle)) {
            // TEMP DEBUG
            static uint32_t fails = 0, lastLog = 0;
            fails++;
            if (millis() - lastLog > 500) { lastLog = millis(); Log::out().printf("DBG notify failed, total %u (last size %u)\n", (unsigned)fails, (unsigned)count); }
            // Usually out of NimBLE buffers: keep the data and retry on the next loop
            break;
        }
        txBuffer.consume(count);
    }
}
