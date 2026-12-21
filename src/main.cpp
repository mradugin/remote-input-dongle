#include <Bounce2.h>
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <FastLED.h>
#include "Led.h"
#include "USB.h"
#include "USBHIDKeyboard.h"
#include "USBHIDMouse.h"
#include "UsbCdcPort.h"
#include "LedConfig.h"
#include "RemoteInputService.h"
#include "DeviceInfoService.h"
#include "NusService.h"
#include "SecurityManager.h"
#include "Log.h"

const uint8_t BootButtonPin = 0;  // ESP32-S3 boot button
Bounce2::Button bootButton = Bounce2::Button();

LED statusLed;

USBHIDKeyboard keyboard;
USBHIDMouse mouse;
UsbCdcPort usbSerial;

SecurityManager securityManager(bootButton, statusLed, keyboard);

RemoteInputService remoteInputService(keyboard, mouse, statusLed);
DeviceInfoService deviceInfoService;

StreamSelector streamSelector(usbSerial, Serial);
NusService nusService(streamSelector, statusLed);

void setup() {
    // UART0 doubles as the NUS hardware stream: give it buffers so writes from loop() don't block.
    // Must be set before begin().
    Serial.setRxBufferSize(1024);
    Serial.setTxBufferSize(1024);
    Serial.begin(StreamSelector::LogBaudrate);
    
    USB.productName("Remote Input Dongle");
    USB.manufacturerName("radugin.com");
    USB.begin();
    
    streamSelector.setup();

    keyboard.begin();
    mouse.begin();
    
    bootButton.attach(BootButtonPin, INPUT_PULLUP);
    bootButton.interval(2);
    bootButton.setPressedState(LOW);
    
    statusLed.setup();

    String deviceName = String("Remote Input ") + SecurityManager::getDeviceSerialNumber();
    
    NimBLEDevice::init(deviceName.c_str());
    NimBLEDevice::setPower(ESP_PWR_LVL_N0);
    NimBLEDevice::setMTU(527);
   
    auto server = NimBLEDevice::createServer();
    securityManager.setup(server);
   
    remoteInputService.setup(server);

    deviceInfoService.setSerialNumber(SecurityManager::getDeviceSerialNumber());
    deviceInfoService.setup(server);

    nusService.setup(server);

    statusLed.setMode(LedAdvertisingMode);

    auto advertising = server->getAdvertising();
    DeviceInfoService::advertise(advertising);
    RemoteInputService::advertise(advertising);
    nusService.advertise(advertising);
    advertising->setName(deviceName.c_str());
    advertising->enableScanResponse(true);
    advertising->setPreferredParams(6, 8);
    advertising->start();
    
    Log::out().print(deviceName);
    Log::out().println(" Dongle is Ready!");
}

void loop() {
    bootButton.update();
    statusLed.loop();
    securityManager.loop();
    remoteInputService.loop();
    nusService.loop();

    yield();
}