#include "Led.h"

const unsigned long ONE_TIME_BLINK_INTERVAL = 200;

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
    led_ = color;
    oneTimeBlinkStart_ = millis();
    FastLED.show();
}

void LED::setMode(LedMode mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    ledMode_ = mode;
    led_ = mode.onColor_;
    lastBlinkTime_ = millis();
    ledState_ = true;
    FastLED.show();
}

void LED::loop() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (oneTimeBlinkStart_ != 0) {
        if (oneTimeBlinkStart_ + ONE_TIME_BLINK_INTERVAL > millis()) {
            return;
        }
        else {
            oneTimeBlinkStart_ = 0;
        }
    }
    if (ledMode_.blinkInterval_ > 0) {
        if (lastBlinkTime_ + ledMode_.blinkInterval_ < millis()) {
            ledState_ = !ledState_;
            led_ = ledState_ ? ledMode_.onColor_ : ledMode_.offColor_;
            lastBlinkTime_ = millis();
            FastLED.show();
        }
    }
    else {
        if (led_ != ledMode_.onColor_) {
            led_ = ledMode_.onColor_;
            FastLED.show();
        }
    }
} 