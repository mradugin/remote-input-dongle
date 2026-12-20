#pragma once

#include <Arduino.h>

// Debug log output. Goes to Serial (UART0) unless disabled, which happens while
// UART0 is used as the NUS data stream, so log text never mixes with user data.
namespace Log {
    void setEnabled(bool enabled);
    bool isEnabled();
    Print& out();
}
