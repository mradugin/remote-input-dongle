#pragma once

#include <Arduino.h>
#include <FastLED.h>
#include <mutex>

class LedMode {
public:
    LedMode(CRGB onColor, CRGB offColor, unsigned long blinkInterval): 
        onColor_(onColor), offColor_(offColor), blinkInterval_(blinkInterval) {}
    explicit LedMode(CRGB onColor) : onColor_(onColor) {}

    CRGB onColor_;
    CRGB offColor_;
    unsigned long blinkInterval_ {0};
};

class LED {
public:
    void setup();
    void blinkOnce(CRGB color);
    void setMode(LedMode mode);
    void loop();

private:
    CRGB led_;
    unsigned long oneTimeBlinkStart_ {0};
    LedMode ledMode_{CRGB::Black};
    bool ledState_ {false};
    unsigned long lastBlinkTime_ {0};
    std::mutex mutex_;
};

 