#include <Bounce2.h>
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include "nimble/nimble/host/services/gap/include/services/gap/ble_svc_gap.h"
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
const uint16_t AppearanceGenericHid = 0x03C0;  // Bluetooth SIG appearance "Generic HID"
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

    // Shown as the device category (icon) by Windows and others; 0 means unknown
    ble_svc_gap_device_appearance_set(AppearanceGenericHid);

    // Advertising and scan response packets hold 31 bytes each, so they are built explicitly:
    // advertisement = flags (3) + Remote Input service UUID (18) + appearance (4),
    // scan response = complete name. The DIS and NUS UUIDs don't fit; the app scans for the
    // Remote Input or the NUS UUID, so the Remote Input one is enough. (Adding everything to one
    // packet silently dropped the name, and Windows then listed an "Unknown device".)
    NimBLEAdvertisementData advertisementData;
    advertisementData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
    RemoteInputService::advertise(advertisementData);
    advertisementData.setAppearance(AppearanceGenericHid);

    NimBLEAdvertisementData scanResponseData;
    scanResponseData.setName(deviceName.c_str());

    auto advertising = server->getAdvertising();
    advertising->setAdvertisementData(advertisementData);
    advertising->setScanResponseData(scanResponseData);
    advertising->enableScanResponse(true);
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