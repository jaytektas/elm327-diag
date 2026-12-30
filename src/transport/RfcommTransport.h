#pragma once

#include "IElmTransport.h"
#include <cstdint>
#include <string>

namespace elm {

// Direct Linux Bluetooth Classic RFCOMM socket transport (AF_BLUETOOTH / BTPROTO_RFCOMM).
// Connects straight to a paired ELM327 MAC address without requiring `sudo rfcomm bind`.
class RfcommTransport : public IElmTransport {
public:
    explicit RfcommTransport(std::string macAddress, uint8_t channel = 1);
    ~RfcommTransport() override;

    bool open() override;
    void close() override;
    bool isOpen() const override;
    bool exchange(const std::string& command, std::string& response, int timeoutMs = 3000) override;

    std::string description() const override;
    std::string lastError() const override;

private:
    bool tryConnectChannel(uint8_t ch, int timeoutMs);

    std::string m_mac;
    uint8_t     m_channel{1};
    int         m_fd{-1};
    std::string m_lastError;
};

} // namespace elm
