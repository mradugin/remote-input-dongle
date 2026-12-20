#include "Log.h"
#include <atomic>

namespace {
    class NullPrint : public Print {
    public:
        size_t write(uint8_t) override { return 1; }
        size_t write(const uint8_t*, size_t size) override { return size; }
    };

    NullPrint nullPrint;
    std::atomic<bool> enabled {true};
}

namespace Log {
    void setEnabled(bool value) { enabled = value; }
    bool isEnabled() { return enabled; }
    Print& out() { return enabled ? static_cast<Print&>(Serial) : static_cast<Print&>(nullPrint); }
}
