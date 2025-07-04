#ifndef LED_CONFIG_H
#define LED_CONFIG_H

#include <FastLED.h>

const LedMode LedAdvertisingMode        {CRGB::Blue, CRGB::Black, 1000};
const LedMode LedPairingMode            {CRGB::Yellow};
const LedMode LedPairingRejectedMode    {CRGB::Red};
const LedMode LedPairingConfirmedMode   {CRGB::Green};
const LedMode LedConnectedMode          {CRGB::Blue};
const CRGB LedKeyboardEventColor        {CRGB::Red};
const CRGB LedMouseEventColor           {CRGB::Green};
const CRGB LedNusTxColor                {CRGB::White};
const CRGB LedNusRxColor                {CRGB::Black};

#endif // LED_CONFIG_H 