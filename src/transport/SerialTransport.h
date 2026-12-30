#pragma once

#include "IElmTransport.h"
#include <j/io/SerialPort.h>
#include <string>

namespace elm {

// Serial transport backed by JFramework's JSerialPort (uses claim()/readClaimed() for
// wire-speed request/reply exchanges on /dev/rfcomm*, /dev/ttyUSB*, /dev/ttyACM*, COM*).
class SerialTransport : public IElmTransport {
public:
    SerialTransport(std::string portPath,
                    jf::JSerialPort::JBaudRate baud = jf::JSerialPort::JBaudRate::B38400_);
    ~SerialTransport() override;

    bool open() override;
    void close() override;
    bool isOpen() const override;
    bool exchange(const std::string& command, std::string& response, int timeoutMs = 3000) override;

    std::string description() const override;
    std::string lastError() const override;

private:
    std::string                m_portPath;
    jf::JSerialPort::JBaudRate m_baud;
    jf::JSerialPort            m_serial;
    std::string                m_lastError;
};

} // namespace elm
