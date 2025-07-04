#ifndef USB_COMPAT_H
#define USB_COMPAT_H

#include <Arduino.h>

static const size_t MaxKeysInReport = 6;

#ifdef ARDUINO_USB_MODE
#include "USB.h"
#include "USBCDC.h"
#include "USBHIDKeyboard.h"
#include "USBHIDMouse.h"
#else

class USBCDC {
public:
    void begin(unsigned long baud) {}
    void write(const uint8_t *buffer, size_t size) {}
    void write(uint8_t c) {}
    int available() { return 0; }
    int read() { return -1; }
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

#endif // USB_COMPAT_H 