#pragma once

#include <string>

namespace elm {

// Abstract byte-stream / prompt transport to an ELM327 adapter (Bluetooth Classic RFCOMM,
// Bluetooth Low Energy GATT, POSIX/Win32 SerialPort, or built-in OBD-II Simulator).
// No GUI headers ever enter this layer.
class IElmTransport {
public:
    virtual ~IElmTransport() = default;

    virtual bool open() = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;

    // Send a command (caller supplies without CR; transport appends '\r') and wait for
    // the ELM327 '>' prompt or timeoutMs. Returns true if a prompt-terminated reply arrived.
    virtual bool exchange(const std::string& command, std::string& response, int timeoutMs = 3000) = 0;

    virtual std::string description() const = 0;
    virtual std::string lastError() const = 0;
};

} // namespace elm
