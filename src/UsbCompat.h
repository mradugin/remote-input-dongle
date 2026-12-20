#pragma once

#include <Arduino.h>

static const size_t MaxKeysInReport = 6;

#ifdef ARDUINO_USB_MODE
#include "USB.h"
#include "USBCDC.h"
#include "esp32-hal-tinyusb.h"
#include "USBHIDKeyboard.h"
#include "USBHIDMouse.h"

class USBCDCEx : public USBCDC {
public:
    USBCDCEx(uint8_t itf=0) : USBCDC(itf) {}

    // keep in sync with MAX_USB_CDC_DEVICES in USBCDC.cpp
    static constexpr size_t MAX_USB_CDC_DEVICES = 2;
    
    size_t readBytes(uint8_t *buffer, size_t size) override
    {
        if(itf >= MAX_USB_CDC_DEVICES || rx_queue == NULL){
            return 0;
        }
        uint8_t c = 0;
        size_t count = 0;
        while(count < size && xQueueReceive(rx_queue, &c, pdMS_TO_TICKS(_timeout))){
            buffer[count++] = c;
        }
        return count;
    }

    // True when the host has the port open (DTR set), i.e. write() can make progress.
    bool isOpen() const
    {
        return itf < MAX_USB_CDC_DEVICES && tud_cdc_n_connected(itf);
    }

};

#else

class USBCDCEx {
public:
    void begin(unsigned long baud) {}
    void write(const uint8_t *buffer, size_t size) {}
    void write(uint8_t c) {}
    int available() { return 0; }
    int read() { return -1; }
};

class USBCDCEx : public USBCDC {
public:
    USBCDCEx() : USBCDC() {}
    
    // Extended methods can be added here
    void setBufferSize(size_t size) { bufferSize_ = size; }
    size_t getBufferSize() const { return bufferSize_; }
    
private:
    size_t bufferSize_ = 256;
};

struct KeyReport {
    uint8_t modifiers;
    uint8_t reserved;
    uint8_t keys[MaxKeysInReport];
};

class USBHIDKeyboard {
public:
    void begin() {}
    void sendReport(KeyReport* report) {}
    size_t write(const uint8_t *buffer, size_t size) {
        return size;
    }
    void write(uint8_t key) {}
    void releaseAll() {}
};

class USBHIDMouse {  
public:
    void begin() {}
    void move(int x, int y, int wheel, int pan) {}
    void press(int buttons) {}
    void release() {}
};
#endif 