#include <Bounce2.h>
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <FastLED.h>
#include "Led.h"
#include "UsbCompat.h"
#include "LedConfig.h"
#include "RemoteInputService.h"
#include "DeviceInfoService.h"
#include "NusService.h"
#include "SecurityManager.h"

const uint8_t BootButtonPin = 0;  // ESP32-S3 boot button
Bounce2::Button bootButton = Bounce2::Button();

LED statusLed;

USBHIDKeyboard keyboard;
USBHIDMouse mouse;
USBCDCEx usbSerial;

SecurityManager securityManager(bootButton, statusLed, keyboard);

RemoteInputService remoteInputService(keyboard, mouse, statusLed);
DeviceInfoService deviceInfoService;
NusService nusService(usbSerial, statusLed);

void setup() {
    Serial.begin(115200);
    
#ifdef ARDUINO_USB_MODE
    USB.productName("Remote Input Dongle");
    USB.manufacturerName("radugin.com");
    USB.begin();
#endif
    usbSerial.begin(115200);
    usbSerial.setTimeout(1);

    keyboard.begin();
    mouse.begin();
    
    bootButton.attach(BootButtonPin, INPUT_PULLUP);
    bootButton.interval(2);
    bootButton.setPressedState(LOW);
    
    statusLed.setup();

    String deviceName = String("Remote Input ") + SecurityManager::getDeviceSerialNumber();
    
    NimBLEDevice::init(deviceName.c_str());
    NimBLEDevice::setPower(ESP_PWR_LVL_N0);
    NimBLEDevice::setMTU(256);
   
    auto server = NimBLEDevice::createServer();
    securityManager.setup(server);
   
    remoteInputService.setup(server);

    deviceInfoService.setSerialNumber(SecurityManager::getDeviceSerialNumber());
    deviceInfoService.setup(server);

    nusService.setup(server);
    nusService.setBufferSize(NimBLEDevice::getMTU() - 3);

    statusLed.setMode(LedAdvertisingMode);

    auto advertising = server->getAdvertising();
    DeviceInfoService::advertise(advertising);
    RemoteInputService::advertise(advertising);
    NusService::advertise(advertising);
    advertising->setName(deviceName.c_str());
    advertising->enableScanResponse(true);
    advertising->setPreferredParams(6, 8);
    advertising->start();
    
    Serial.print(deviceName);
    Serial.println(" Dongle is Ready!");
}

void loop() {
    bootButton.update();
    statusLed.loop();
    securityManager.loop();
    nusService.loop();
    
    yield();
}