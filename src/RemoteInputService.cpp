#include "RemoteInputService.h"
#include "Led.h"
#include "LedConfig.h"
#include "Log.h"

static constexpr size_t MaxKeysInReport = sizeof(KeyReport::keys);

// NimBLE host task: validate and queue only, never block here
void KeyboardCallbacks::onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) {
    const NimBLEAttValue& value = pCharacteristic->getValue();
    // Format: modifiers, key1 [, key2, key3, key4, key5, key6]
    if (value.size() >= 2 && value.size() <= 1 + MaxKeysInReport) {
        service_.enqueue(RemoteInputService::EventType::Keyboard, value.data(), value.size());
    }
}

void MouseCallbacks::onWrite(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& ) {
    const NimBLEAttValue& value = pCharacteristic->getValue();
    // Format: buttons, x, y [, wheel [, pan]]
    if (value.size() >= 3 && value.size() <= 5) {
        service_.enqueue(RemoteInputService::EventType::Mouse, value.data(), value.size());
    }
}

void StatusCallbacks::onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) {
    uint8_t status = 1;
    pCharacteristic->setValue(&status, sizeof(status));
}

RemoteInputService::RemoteInputService(USBHIDKeyboard& keyboard, USBHIDMouse& mouse, LED& statusLed)
    : keyboard_(keyboard), mouse_(mouse), statusLed_(statusLed) {
}

RemoteInputService::~RemoteInputService() {
    if (keyboardCallbacks_) {
        delete keyboardCallbacks_;
    }
    if (mouseCallbacks_) {
        delete mouseCallbacks_;
    }
    if (statusCallbacks_) {
        delete statusCallbacks_;
    }
    delete hidStatsCallbacks_;
    if (queue_) {
        vQueueDelete(queue_);
    }
}

bool RemoteInputService::enqueue(EventType type, const uint8_t* data, size_t length) {
    Event event;
    event.type = type;
    event.length = std::min(length, MaxEventSize);
    memcpy(event.data, data, event.length);
    // Zero timeout: never block the NimBLE host task
    if (!queue_ || xQueueSend(queue_, &event, 0) != pdTRUE) {
        droppedEvents_++;
        return false;
    }
    if (type == EventType::Keyboard) {
        keyboardEvents_++;
    } else {
        mouseEvents_++;
    }
    return true;
}

RemoteInputService::Stats RemoteInputService::getStats() const {
    return Stats{keyboardEvents_, mouseEvents_, droppedEvents_};
}

void HidStatsCallbacks::onRead(NimBLECharacteristic *pCharacteristic, NimBLEConnInfo& connInfo) {
    // 3 x uint32 little-endian: keyboard events, mouse events, dropped events
    const RemoteInputService::Stats stats = service_.getStats();
    const uint32_t values[] = {stats.keyboardEvents, stats.mouseEvents, stats.droppedEvents};
    uint8_t buf[sizeof(values)];
    for (size_t i = 0; i < 3; i++) {
        for (size_t b = 0; b < 4; b++) {
            buf[i * 4 + b] = (values[i] >> (8 * b)) & 0xff;
        }
    }
    pCharacteristic->setValue(buf, sizeof(buf));
}

void RemoteInputService::loop() {
    Event event;
    // A few events per call so a burst does not hold up the rest of the loop
    for (int i = 0; i < 8 && xQueueReceive(queue_, &event, 0) == pdTRUE; i++) {
        if (event.type == EventType::Keyboard) {
            sendKeyboard(event);
        } else {
            sendMouse(event);
        }
    }
    const uint32_t dropped = droppedEvents_;
    if (dropped != reportedDropped_) {
        Log::out().printf("HID: queue full, dropped %u events\n", dropped - reportedDropped_);
        reportedDropped_ = dropped;
    }
}

void RemoteInputService::sendKeyboard(const Event& event) {
    statusLed_.blinkOnce(LedKeyboardEventColor);
    KeyReport report;
    memset(&report, 0, sizeof(report));
    report.modifiers = event.data[0];
    const size_t keysSize = event.length - 1;
    memcpy(report.keys, event.data + 1, keysSize);

    Log::out().print("Keyboard event: ");
    Log::out().print(report.modifiers);
    for (size_t i = 0; i < keysSize; i++) {
        Log::out().print(", ");
        Log::out().print(report.keys[i]);
    }
    Log::out().println();

    keyboard_.sendReport(&report);
}

void RemoteInputService::sendMouse(const Event& event) {
    statusLed_.blinkOnce(LedMouseEventColor);
    const uint8_t buttons = event.data[0];
    const int8_t x = event.data[1];
    const int8_t y = event.data[2];
    const int8_t wheel = (event.length > 3) ? event.data[3] : 0;
    const int8_t pan = (event.length > 4) ? event.data[4] : 0;

    Log::out().printf("Mouse event: %u, %d, %d, %d, %d\n", buttons, x, y, wheel, pan);

    if (x || y || wheel || pan) {
        mouse_.move(x, y, wheel, pan);
    }
    mouse_.buttons(buttons);
}

void RemoteInputService::advertise(NimBLEAdvertising* advertising) {
    advertising->addServiceUUID(RemoteInputServiceUuid);
}

void RemoteInputService::setup(NimBLEServer* server) {
    auto service = server->createService(RemoteInputServiceUuid);
    
    auto keyboardCharacteristic = service->createCharacteristic(
        KeyboardCharUuid,
        NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    queue_ = xQueueCreate(QueueLength, sizeof(Event));

    keyboardCallbacks_ = new KeyboardCallbacks(*this);
    keyboardCharacteristic->setCallbacks(keyboardCallbacks_);
    
    auto mouseCharacteristic = service->createCharacteristic(
        MouseCharUuid,
        NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_AUTHEN | NIMBLE_PROPERTY::WRITE_ENC
    );
    mouseCallbacks_ = new MouseCallbacks(*this);
    mouseCharacteristic->setCallbacks(mouseCallbacks_);
    
    auto statusCharacteristic = service->createCharacteristic(
        StatusCharUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC
    );
    statusCallbacks_ = new StatusCallbacks();
    statusCharacteristic->setCallbacks(statusCallbacks_);

    auto hidStatsCharacteristic = service->createCharacteristic(
        HidStatsCharUuid,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_AUTHEN | NIMBLE_PROPERTY::READ_ENC
    );
    hidStatsCallbacks_ = new HidStatsCallbacks(*this);
    hidStatsCharacteristic->setCallbacks(hidStatsCallbacks_);
    
    
    Log::out().println("Remote Input Service initialized");
}
