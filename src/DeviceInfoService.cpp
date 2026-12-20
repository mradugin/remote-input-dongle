#include "DeviceInfoService.h"
#include "Log.h"

// Device Information Service implementation
DeviceInfoService::DeviceInfoService() {
}

DeviceInfoService::~DeviceInfoService() {
}

void DeviceInfoService::advertise(NimBLEAdvertising* advertising) {
    advertising->addServiceUUID(DisServiceUuid);
}

void DeviceInfoService::setup(NimBLEServer* server) {
    auto disService = server->createService(DisServiceUuid);

    auto manufacturerNameChar = disService->createCharacteristic(
        ManufacturerNameUuid,
        NIMBLE_PROPERTY::READ
    );
    manufacturerNameChar->setValue("radugin.com");

    auto modelNumberChar = disService->createCharacteristic(
        ModelNumberUuid,
        NIMBLE_PROPERTY::READ
    );
    modelNumberChar->setValue("Remote Input Dongle");

    auto serialNumberChar = disService->createCharacteristic(
        SerialNumberUuid,
        NIMBLE_PROPERTY::READ
    );
    serialNumberChar->setValue(serialNumber_);

    auto firmwareRevChar = disService->createCharacteristic(
        FirmwareRevUuid,
        NIMBLE_PROPERTY::READ
    );
    firmwareRevChar->setValue("1.0.0");

    auto hardwareRevChar = disService->createCharacteristic(
        HardwareRevUuid,
        NIMBLE_PROPERTY::READ
    );
    hardwareRevChar->setValue("1.0.0");

    disService->start();
    
    Log::out().println("Device Information Service initialized");
}

void DeviceInfoService::setSerialNumber(const String& serialNumber) {
    serialNumber_ = serialNumber;
} 