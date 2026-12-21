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

// blinkOnce() and setMode() may be called from any task (e.g. NimBLE callbacks): they only
// record the requested state. FastLED.show() runs only from loop() in the Arduino loop task,
// because its RMT driver needs far more stack than the NimBLE host task has.
class LED {
public:
    void setup();
    void blinkOnce(CRGB color);
    void setMode(LedMode mode);
    void loop();

private:
    CRGB led_;                          // FastLED buffer, loop task only
    CRGB color_;                        // requested color, guarded by mutex_
    bool dirty_ {false};                // color_ changed since last show, guarded by mutex_
    unsigned long oneTimeBlinkStart_ {0};
    LedMode ledMode_{CRGB::Black};
    bool ledState_ {false};
    unsigned long lastBlinkTime_ {0};
    std::mutex mutex_;
};

 