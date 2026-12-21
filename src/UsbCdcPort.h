#pragma once

#include <Arduino.h>

// Minimal TinyUSB CDC-ACM port, used instead of Arduino's USBCDC.
//
// USBCDC moves every received USB packet from TinyUSB into its own queue from the
// TinyUSB task and drops what does not fit, so a host writing faster than we can
// forward loses data. This class leaves received data in TinyUSB's FIFO until read():
// when the FIFO is full TinyUSB stops accepting OUT packets (NAK), and the host's
// writes block instead of being dropped.
//
// Keeps USBCDC's reboot-to-bootloader on a 1200 baud touch or the esptool DTR/RTS sequence.
//
// Only one instance (interface 0) is supported. Since this replaces USBCDC (whose object
// then is not linked), it provides the TinyUSB CDC callbacks.
// read() and write() must each be called from a single task.
class UsbCdcPort {
public:
    UsbCdcPort();

    // True when the host has the port open (DTR set).
    bool isOpen() const;

    // Bytes waiting in TinyUSB's RX FIFO.
    size_t available() const;
    // Non-blocking: reads up to length bytes, returns the count.
    size_t read(uint8_t* data, size_t length);

    // Free space in TinyUSB's TX FIFO, 0 when the port is not open.
    size_t availableForWrite() const;
    // Non-blocking: queues what fits and starts a transfer, returns the count.
    size_t write(const uint8_t* data, size_t length);
    // Starts a transfer of whatever is queued.
    void flush();

    // Called from the TinyUSB task.
    void onLineState(bool dtr, bool rts);
    void onLineCoding(uint32_t baudrate);

private:
    enum class ResetSequence: uint8_t { Idle, RtsOnly, Both, DtrOnly };

    bool dtr_ {false};
    bool rts_ {false};
    uint32_t baudrate_ {0};
    ResetSequence resetSequence_ {ResetSequence::Idle};
};
