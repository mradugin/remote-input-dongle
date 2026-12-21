#include "Led.h"

const unsigned long ONE_TIME_BLINK_INTERVAL = 50;

void LED::setup() {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint8_t LED_PIN = 21;
    const uint8_t NUM_LEDS = 1;
    const uint8_t LED_BRIGHTNESS = 30;
    FastLED.addLeds<WS2812, LED_PIN, GRB>(&led_, NUM_LEDS);
    FastLED.setBrightness(LED_BRIGHTNESS);
    led_ = CRGB::Black;
    FastLED.show();
}

void LED::blinkOnce(CRGB color) {
    std::lock_guard<std::mutex> lock(mutex_);
    color_ = color;
    oneTimeBlinkStart_ = millis();
    dirty_ = true;
}

void LED::setMode(LedMode mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    ledMode_ = mode;
    color_ = mode.onColor_;
    lastBlinkTime_ = millis();
    ledState_ = true;
    dirty_ = true;
}

void LED::loop() {
    CRGB color;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const unsigned long now = millis();
        if (oneTimeBlinkStart_ != 0) {
            if (now - oneTimeBlinkStart_ < ONE_TIME_BLINK_INTERVAL) {
                // keep showing the one-time blink color
            } else {
                oneTimeBlinkStart_ = 0;
                color_ = ledState_ || ledMode_.blinkInterval_ == 0 ? ledMode_.onColor_ : ledMode_.offColor_;
                dirty_ = true;
            }
        }
        if (oneTimeBlinkStart_ == 0 && ledMode_.blinkInterval_ > 0 && now - lastBlinkTime_ > ledMode_.blinkInterval_) {
            ledState_ = !ledState_;
            color_ = ledState_ ? ledMode_.onColor_ : ledMode_.offColor_;
            lastBlinkTime_ = now;
            dirty_ = true;
        }
        if (!dirty_) {
            return;
        }
        dirty_ = false;
        color = color_;
    }
    led_ = color;
    FastLED.show();
}
