#pragma once

#include "IElmTransport.h"
#include <systemd/sd-bus.h>
#include <string>

namespace elm {

// Bluetooth Low Energy (GATT) ELM327 transport over Linux BlueZ D-Bus (sd-bus).
// Supports standard ELM327 BLE UART profiles:
//   - FFF0 (Notify FFF1 / Write FFF2) — generic BLE ELM327 / Veepeak / Vgate
//   - FFE0 (Notify+Write FFE1)        — HM-10 / generic BLE ELM327
//   - 18F0 (Notify 2AF0 / Write 2AF1) — Vgate iCar Pro / OBDLink CX
//   - Nordic UART (6E400001 / RX 6E400002 / TX 6E400003)
class BleTransport : public IElmTransport {
public:
    explicit BleTransport(std::string macAddress, std::string devicePath = {});
    ~BleTransport() override;

    bool open() override;
    void close() override;
    bool isOpen() const override;
    bool exchange(const std::string& command, std::string& response, int timeoutMs = 3000) override;

    std::string description() const override;
    std::string lastError() const override;

    // Called from sd-bus signal callback when notification bytes arrive.
    void onNotifyBytes(const uint8_t* data, size_t len);

private:
    bool discoverCharacteristics();

    std::string  m_mac;
    std::string  m_devicePath;
    std::string  m_writeCharPath;
    std::string  m_notifyCharPath;
    sd_bus*      m_bus{nullptr};
    sd_bus_slot* m_notifySlot{nullptr};
    bool         m_open{false};
    std::string  m_rxAccum;
    std::string  m_lastError;
};

} // namespace elm
