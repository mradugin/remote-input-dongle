#include "NusService.h"
#include "Led.h"
#include "UsbCompat.h"
#include "LedConfig.h"
#include "RingBuffer.h"
#include "StringSplitIterator.h"
#include <USBCDC.h>
#include <HardwareSerial.h>

#define USE_RX_BUFFER 1
#define USE_SERIAL_RX_CALLBACKS 1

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

static constexpr int parityFromString(const char* parity) {
    if (strcmp(parity, "N") == 0) {
        return ParityNone;
    } else if (strcmp(parity, "O") == 0) {
        return ParityOdd;
    } else if (strcmp(parity, "E") == 0) {
        return ParityEven;
    }
    return ParityNone;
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

static constexpr StreamSelector::ActiveStream activeStreamFromString(const char* activeStream) {
    if (strcmp(activeStream, "USB") == 0) {
        return StreamSelector::ActiveStream::USB;
    } else if (strcmp(activeStream, "Hardware") == 0) {
        return StreamSelector::ActiveStream::Hardware;
    }
    return StreamSelector::ActiveStream::USB;
}

StreamSelector::StreamSelector(USBCDC& usbSerial, HardwareSerial& hardwareSerial): 
    usbSerial_(usbSerial), hardwareSerial_(hardwareSerial) {
}

StreamSelector::~StreamSelector() {
}

void StreamSelector::setParams(int baudrate, int dataBits, int parity, int stopBits) {
    uint32_t config = convertToSerialConfig(dataBits, parity, stopBits);
    if (activeStream_ == ActiveStream::Hardware && (baudrate_ != baudrate || dataBits_ != dataBits || parity_ != parity || stopBits_ != stopBits)) {
        baudrate_ = baudrate;
        dataBits_ = dataBits;
        parity_ = parity;
        stopBits_ = stopBits;
        //hardwareSerial_.end();
        hardwareSerial_.begin(baudrate_, convertToSerialConfig(dataBits, parity, stopBits));
    }
}

void StreamSelector::setup() {
    setActive(activeStream_, true);
}

void StreamSelector::setActive(ActiveStream activeStream, bool force) {
    if (activeStream_ != activeStream || force) {
        activeStream_ = activeStream;
        if (activeStream_ == ActiveStream::USB) {
            //hardwareSerial_.end();
            usbSerial_.setTimeout(0);
            usbSerial_.begin();
#if defined(USE_SERIAL_RX_CALLBACKS)
            arduino_usb_event_handler_register_with(ARDUINO_USB_CDC_EVENTS, ARDUINO_USB_CDC_ANY_EVENT, &StreamSelector::usbEventCallback, this);
#endif
        } else {
            //usbSerial_.end();
            hardwareSerial_.begin(baudrate_, convertToSerialConfig(dataBits_, parity_, stopBits_));
            hardwareSerial_.setTimeout(1);
#if defined(USE_SERIAL_RX_CALLBACKS)
            hardwareSerial_.onReceive(std::bind(&StreamSelector::hardwareSerialReceiveCallback, this));
#endif
        }
    }
}

Stream* StreamSelector::getStream() { return (activeStream_ == ActiveStream::USB) ? (Stream*)&usbSerial_ : (Stream*)&hardwareSerial_; }

void StreamSelector::hardwareSerialReceiveCallback() {
    if (activeStream_ != ActiveStream::Hardware) {
        return;
    }
    if (!nusTxCharacteristic_) {
        Serial.println("NUS Hardware TX characteristic not set");
        return;
    }
    auto bufSize = std::min((size_t)hardwareSerial_.available(), serialBufferSize_);
    uint8_t buf[bufSize];
    size_t count = hardwareSerial_.readBytes(buf, bufSize);
    if (count > 0) {
        nusTxCharacteristic_->notify(buf, count);
    }
}

void StreamSelector::usbEventCallback(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    StreamSelector* streamSelector = (StreamSelector*)arg;
    if (streamSelector->getActive() != StreamSelector::ActiveStream::USB) {
        return;
    }
    if (event_base == ARDUINO_USB_CDC_EVENTS) {
        arduino_usb_cdc_event_data_t *data = (arduino_usb_cdc_event_data_t *)event_data;
        if (event_id == ARDUINO_USB_CDC_RX_EVENT) {
            // Serial.print("NUS USB RX: ");
            // Serial.print(data->rx.len);
            // Serial.println(" bytes");
            auto bufSize = std::min(data->rx.len, streamSelector->serialBufferSize_);
            uint8_t buf[bufSize];
            size_t count = streamSelector->getStream()->readBytes(buf, bufSize);
            if (count > 0) {
                auto written = streamSelector->txBuffer_.write(buf, count);
                if (written < count) {
                    Serial.print("NUS USB TX buffer overflow, dropped ");
                    Serial.print(count - written);
                    Serial.println(" bytes");
                }
                // if (streamSelector->nusTxCharacteristic_) {
                //     if (!streamSelector->nusTxCharacteristic_->notify(buf, count)) {
                //         Serial.println("NUS USB TX notification failed");
                //     }
                // }
            }
        }
        else if (event_id == ARDUINO_USB_CDC_RX_OVERFLOW_EVENT) {
            Serial.print("NUS USB RX overflow: ");
            Serial.print(data->rx_overflow.dropped_bytes);
            Serial.println(" bytes");
        }
    }
}

class NusRxCallbacks: public NimBLECharacteristicCallbacks {
    public:
        NusRxCallbacks(RingBuffer& rxBuffer, LED& statusLed, StreamSelector& streamSelector): rxBuffer_(rxBuffer), statusLed_(statusLed), streamSelector_(streamSelector) {}
    private:
        void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override {
            auto&& value = pCharacteristic->getValue();
            if (value.length() > 0) {
                statusLed_.blinkOnce(LedNusRxColor);
#if defined(USE_RX_BUFFER)
                size_t written = rxBuffer_.write(value.data(), value.length());
                if (written < value.length()) {
                    Serial.print("NUS RX buffer overflow, dropped ");
                    Serial.print(value.length() - written);
                    Serial.println(" bytes");
                }
#else
                streamSelector_.getStream()->write(value.data(), value.length());
#endif
                //Serial.print("NUS RX: ");
                //Serial.print(written);
                //Serial.println(" bytes buffered");
            }
        }
    private:
        RingBuffer& rxBuffer_;
        StreamSelector& streamSelector_;
        LED& statusLed_;
    };
    
class NusTxCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusTxCallbacks(StreamSelector& streamSelector, LED& statusLed): 
        streamSelector_(streamSelector), statusLed_(statusLed) {}
    
    void onSubscribe(NimBLECharacteristic* pCharacteristic, NimBLEConnInfo& connInfo, uint16_t subValue) override
    {
        if (subValue > 0) {
            isSubscribed_ = true;
        } else {
            isSubscribed_ = false;
        }
        Serial.print("NUS TX subscription: ");
        Serial.println(isSubscribed_ ? "subscribed" : "unsubscribed");    
    }

    void setSubscribed(bool subscribed) { isSubscribed_ = subscribed; }
    bool isSubscribed() const { return isSubscribed_; }
    
private:
    StreamSelector& streamSelector_;
    LED& statusLed_;
    bool isSubscribed_ {false};
};

class NusExtStreamCallbacks: public NimBLECharacteristicCallbacks {
    public:
        NusExtStreamCallbacks(StreamSelector& streamSelector): streamSelector_(streamSelector) {}
    private:
        void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override {
            String value = pCharacteristic->getValue();
            streamSelector_.setActive(activeStreamFromString(value.c_str()));
            Serial.print("NUS set stream: ");
            Serial.println(activeStreamToString(streamSelector_.getActive()));
        }
        void onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) override {
            String value = activeStreamToString(streamSelector_.getActive());
            pCharacteristic->setValue(value);
            Serial.print("NUS get stream: ");
            Serial.println(value);
        }
    private:
        StreamSelector& streamSelector_;
    };

class NusExtParamsCallbacks: public NimBLECharacteristicCallbacks {
public:
    NusExtParamsCallbacks(StreamSelector& streamSelector): streamSelector_(streamSelector) {}
private:
    void onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) override {
        String value = pCharacteristic->getValue().c_str(); // Format: baudrate,data bits,parity,stop bits
        StringSplitIterator it(value, ",");
        String baudrate, dataBits, parity, stopBits;
        Serial.print("NUS unparsed params: ");
        Serial.println(value);
        if (it.next(baudrate) && it.next(dataBits) && it.next(parity) && it.next(stopBits)) {
            Serial.print("NUS parsed params: ");
            Serial.print(baudrate);
            Serial.print(",");
            Serial.print(dataBits);
            Serial.print(",");
            Serial.print(parity);
            Serial.print(",");
            Serial.println(stopBits);
            streamSelector_.setParams(baudrate.toInt(), dataBits.toInt(), parityFromString(parity.c_str()), stopBits.toInt());
        }
        else {
            Serial.println("NUS set params: invalid format");
        }
    }
    void onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) override {
        uint32_t baudrate = streamSelector_.getBaudrate();
        int dataBits = streamSelector_.getDataBits();
        int parity = streamSelector_.getParity();
        int stopBits = streamSelector_.getStopBits();
        String value;
        value.concat(baudrate);
        value.concat(",");
        value.concat(dataBits);
        value.concat(",");
        value.concat(parityToString(parity));
        value.concat(",");
        value.concat(stopBits);
        Serial.print("NUS get params: ");
        Serial.println(value);

        pCharacteristic->setValue(value);
    }
private:
    StreamSelector& streamSelector_;
};

NusService::NusService(StreamSelector& streamSelector, LED& statusLed) 
    : streamSelector_(streamSelector), statusLed_(statusLed), rxBuffer_(RingBufferSize), txBuffer_(RingBufferSize) {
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
    advertising->addServiceUUID(service_->getUUID());
    advertising->addServiceUUID(extService_->getUUID());
}

void NusService::setup(NimBLEServer* server) {
    service_ = server->createService(NusServiceUuid);
    
    auto nusRxCharacteristic = service_->createCharacteristic(
        NusRxCharUuid,
        NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    nusRxCallbacks_ = new NusRxCallbacks(rxBuffer_, statusLed_, streamSelector_);
    nusRxCharacteristic->setCallbacks(nusRxCallbacks_);
    
    nusTxCharacteristic_ = service_->createCharacteristic(
        NusTxCharUuid,
        NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC
    );
    nusTxCallbacks_ = new NusTxCallbacks(streamSelector_, statusLed_);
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

    streamSelector_.setNusTxCharacteristic(nusTxCharacteristic_);
    
    service_->start();
    extService_->start();

    Serial.println("NUS Service initialized");
}

void NusService::loop() {
    handleSerialData();
}

void NusService::handleSerialData() {
    // // Handle RX data from ring buffer to serial
    // if (!rxBuffer_.isEmpty()) {
    //     size_t count = rxBuffer_.read(serialBuffer_, serialBufferSize_);
    //     if (count > 0) {
    //         streamSelector_.getStream()->write(serialBuffer_, count);
    //         //Serial.print("NUS RX to serial: ");
    //         //Serial.print(count);
    //         //Serial.println(" bytes");
    //     }
    // }

    if (!streamSelector_.getTxBuffer().isEmpty()) {
        size_t count = streamSelector_.getTxBuffer().read(serialBuffer_, serialBufferSize_);
        if (count > 0) {
            int tries = 0;
            while (!nusTxCharacteristic_->notify(serialBuffer_, count) && tries < 10) {
                delay(1);
                tries++;
            }
            if (tries == 10) {
                Serial.println("NUS TX notification failed");
            }
        }
    }
    
    // try: https://github.com/Tirus42/Arduino-BLE-Remote/blob/63fa750f3a107f4e9e1632da58717147d136a5e7/arduino-library/src/AsyncBLECharacteristicWriter.cpp
#if !defined(USE_SERIAL_RX_CALLBACKS)
    // Handle TX data from serial to BLE
    if (nusTxCallbacks_ && nusTxCallbacks_->isSubscribed()) {
        size_t count = streamSelector_.getStream()->readBytes(serialBuffer_, serialBufferSize_);
        if (count > 0) {
            statusLed_.blinkOnce(LedNusTxColor);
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
#endif
}
