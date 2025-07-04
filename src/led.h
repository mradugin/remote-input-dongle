#ifndef LED_H
#define LED_H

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
    void setVolatileColor(CRGB color);
    void setMode(LedMode mode);
    void loop();

private:
    CRGB led_;
    LedMode ledMode_{CRGB::Black};
    bool ledState_ {false};
    unsigned long lastBlinkTime_ {0};
    std::mutex mutex_;
};

#endif // LED_H 