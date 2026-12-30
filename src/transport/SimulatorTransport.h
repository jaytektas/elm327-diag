#pragma once

#include "IElmTransport.h"
#include <chrono>
#include <string>
#include <vector>

namespace elm {

// Built-in ELM327 v1.5 + OBD-II ISO 15765-4 CAN ECU simulator.
// Provides dynamic driving physics (RPM, speed, coolant warmup, fuel trims, MAP/MAF,
// O2 voltages, timing advance), realistic DTCs, freeze frame, readiness monitors, and VIN
// so the entire diagnostic suite can be exercised without a vehicle attached.
class SimulatorTransport : public IElmTransport {
public:
    SimulatorTransport();
    ~SimulatorTransport() override = default;

    bool open() override;
    void close() override;
    bool isOpen() const override;
    bool exchange(const std::string& command, std::string& response, int timeoutMs = 3000) override;

    std::string description() const override;
    std::string lastError() const override;

private:
    double elapsedSec() const;
    std::string handleMode01(const std::string& pidHex);
    std::string handleMode02(const std::string& pidHex);
    std::string handleMode09(const std::string& pidHex);

    bool m_open{false};
    bool m_echo{true};
    bool m_spaces{true};
    bool m_dtcsCleared{false};
    std::chrono::steady_clock::time_point m_startTime;
    std::string m_lastError;
};

} // namespace elm
