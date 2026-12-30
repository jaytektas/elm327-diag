#include "SerialTransport.h"

#include <j/core/Log.h>
#include <chrono>

namespace elm {

SerialTransport::SerialTransport(std::string portPath, jf::JSerialPort::JBaudRate baud)
    : m_portPath(std::move(portPath)), m_baud(baud) {}

SerialTransport::~SerialTransport() {
    close();
}

bool SerialTransport::open() {
    close();
    m_lastError.clear();
    if (!m_serial.open(m_portPath, m_baud)) {
        m_lastError = m_serial.lastError();
        if (m_lastError.empty()) m_lastError = "Failed to open " + m_portPath;
        JLOGC("elm.serial", jf::JLogLevel::Error) << m_lastError;
        return false;
    }
    if (!m_serial.claim()) {
        m_lastError = "Failed to claim serial port " + m_portPath;
        m_serial.close();
        return false;
    }
    m_serial.flushInput();
    JLOGC("elm.serial", jf::JLogLevel::Info) << "Opened serial transport on " << m_portPath;
    return true;
}

void SerialTransport::close() {
    if (m_serial.isOpen()) {
        m_serial.release();
        m_serial.close();
    }
}

bool SerialTransport::isOpen() const {
    return m_serial.isOpen();
}

bool SerialTransport::exchange(const std::string& command, std::string& response, int timeoutMs) {
    response.clear();
    if (!m_serial.isOpen()) {
        m_lastError = "Serial port is not open";
        return false;
    }

    std::string wire = command + "\r";
    std::vector<uint8_t> bytes(wire.begin(), wire.end());
    if (!m_serial.write(bytes)) {
        m_lastError = "Serial write failed on " + m_portPath;
        return false;
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            m_lastError = "Timeout waiting for ELM327 prompt ('>')";
            return false;
        }
        const int remMs = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        auto chunk = m_serial.readClaimed(std::max(1, std::min(remMs, 200)));
        if (chunk.empty()) continue;

        for (uint8_t b : chunk) {
            if (b == '\0') continue;
            if (b == '>') {
                return true;
            }
            response.push_back(static_cast<char>(b));
        }
    }
}

std::string SerialTransport::description() const {
    return "Serial (" + m_portPath + ")";
}

std::string SerialTransport::lastError() const {
    return m_lastError;
}

} // namespace elm
