#include "UsbCdcPort.h"

#include "USB.h"
#include "esp32-hal-tinyusb.h"

namespace {

constexpr uint8_t Itf = 0;
UsbCdcPort* instance = nullptr;

// Same interface layout as Arduino's USBCDC for interface 0
uint16_t loadDescriptor(uint8_t* dst, uint8_t* itf) {
    uint8_t strIndex = tinyusb_add_string_descriptor("TinyUSB CDC");
    uint8_t descriptor[TUD_CDC_DESC_LEN] = {
        // Interface number, string index, EP notification address and size, EP data address (out, in) and size
        TUD_CDC_DESCRIPTOR(*itf, strIndex, 0x85, CFG_TUD_ENDPOINT_SIZE, 0x03, 0x84, CFG_TUD_ENDPOINT_SIZE)
    };
    *itf += 2;
    memcpy(dst, descriptor, TUD_CDC_DESC_LEN);
    return TUD_CDC_DESC_LEN;
}

} // namespace

// TinyUSB callbacks (TinyUSB task). They override TinyUSB's weak defaults.
extern "C" void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
    if (itf == Itf && instance) {
        instance->onLineState(dtr, rts);
    }
}

extern "C" void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* lineCoding) {
    if (itf == Itf && instance) {
        instance->onLineCoding(lineCoding->bit_rate);
    }
}

UsbCdcPort::UsbCdcPort() {
    // Must run before USB.begin(), i.e. from a global constructor
    tinyusb_enable_interface(USB_INTERFACE_CDC, TUD_CDC_DESC_LEN, loadDescriptor);
    instance = this;
}

bool UsbCdcPort::isOpen() const {
    return tud_cdc_n_connected(Itf);
}

size_t UsbCdcPort::available() const {
    return tud_cdc_n_available(Itf);
}

size_t UsbCdcPort::read(uint8_t* data, size_t length) {
    // Reading frees FIFO space, and TinyUSB then accepts the next OUT packet
    return tud_cdc_n_read(Itf, data, length);
}

size_t UsbCdcPort::availableForWrite() const {
    return isOpen() ? tud_cdc_n_write_available(Itf) : 0;
}

size_t UsbCdcPort::write(const uint8_t* data, size_t length) {
    if (!isOpen()) {
        return 0;
    }
    size_t written = tud_cdc_n_write(Itf, data, length);
    tud_cdc_n_write_flush(Itf);
    return written;
}

void UsbCdcPort::flush() {
    if (isOpen()) {
        tud_cdc_n_write_flush(Itf);
    }
}

void UsbCdcPort::onLineState(bool dtr, bool rts) {
    if (dtr == dtr_ && rts == rts_) {
        return;
    }
    dtr_ = dtr;
    rts_ = rts;

    // esptool / Arduino IDE reset into the bootloader: RTS, DTR+RTS, DTR, none
    ResetSequence next = ResetSequence::Idle;
    if (!dtr && rts) {
        next = (resetSequence_ == ResetSequence::Idle) ? ResetSequence::RtsOnly : ResetSequence::Idle;
    } else if (dtr && rts) {
        next = (resetSequence_ == ResetSequence::RtsOnly) ? ResetSequence::Both : ResetSequence::Idle;
    } else if (dtr && !rts) {
        next = (resetSequence_ == ResetSequence::Both) ? ResetSequence::DtrOnly : ResetSequence::Idle;
    } else if (resetSequence_ == ResetSequence::DtrOnly) {
        usb_persist_restart(RESTART_BOOTLOADER);
    }
    resetSequence_ = next;
}

void UsbCdcPort::onLineCoding(uint32_t baudrate) {
    // Arduino IDE / PlatformIO "1200 baud touch" reboots into the bootloader
    if (baudrate == 1200 && baudrate != baudrate_) {
        usb_persist_restart(RESTART_BOOTLOADER);
    }
    baudrate_ = baudrate;
}
