#ifndef DEVICE_INFO_SERVICE_H
#define DEVICE_INFO_SERVICE_H

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>

class DeviceInfoService {
public:
    DeviceInfoService();
    ~DeviceInfoService();
    
    void setup(NimBLEServer* server);
    void setSerialNumber(const String& serialNumber);

    static void advertise(NimBLEAdvertising* advertising);
private:
    static constexpr const char* DisServiceUuid         {"180A"};
    static constexpr const char* ManufacturerNameUuid   {"2A29"};
    static constexpr const char* ModelNumberUuid        {"2A24"};
    static constexpr const char* SerialNumberUuid       {"2A25"};
    static constexpr const char* FirmwareRevUuid        {"2A26"};
    static constexpr const char* HardwareRevUuid        {"2A27"};

    String serialNumber_;
};

#endif // DEVICE_INFO_SERVICE_H 