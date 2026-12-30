#include "SimulatorTransport.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <thread>

namespace elm {

namespace {

std::string upperClean(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        if (!std::isspace(static_cast<unsigned char>(c)))
            out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string hexByte(int v) {
    char buf[4];
    std::snprintf(buf, sizeof(buf), "%02X", std::clamp(v, 0, 255));
    return buf;
}

std::string hexWord(int v) {
    char buf[8];
    int clamped = std::clamp(v, 0, 65535);
    std::snprintf(buf, sizeof(buf), "%02X %02X", (clamped >> 8) & 0xFF, clamped & 0xFF);
    return buf;
}

} // namespace

SimulatorTransport::SimulatorTransport()
    : m_startTime(std::chrono::steady_clock::now()) {}

bool SimulatorTransport::open() {
    m_open = true;
    m_startTime = std::chrono::steady_clock::now();
    m_dtcsCleared = false;
    return true;
}

void SimulatorTransport::close() {
    m_open = false;
}

bool SimulatorTransport::isOpen() const {
    return m_open;
}

double SimulatorTransport::elapsedSec() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_startTime).count();
}

std::string SimulatorTransport::handleMode01(const std::string& pid) {
    const double t = elapsedSec();
    // Smooth simulated driving cycle (idle -> accelerate -> cruise -> decel)
    const double phase   = std::fmod(t, 40.0);
    const double loadWave = 0.5 + 0.5 * std::sin(t * 0.35);
    const double rpm     = 820.0 + 2650.0 * loadWave + 180.0 * std::sin(t * 2.1);
    const double speed   = (phase < 6.0) ? 0.0 : std::clamp((rpm - 850.0) * 0.036, 0.0, 128.0);
    const double coolant = std::min(91.0, 68.0 + t * 0.28 + 1.5 * std::sin(t * 0.1));
    const double loadPct = std::clamp(18.0 + loadWave * 58.0, 0.0, 100.0);
    const double throttle = std::clamp(12.0 + loadWave * 52.0, 0.0, 100.0);
    const double intakeT = 27.0 + 5.0 * std::sin(t * 0.15);
    const double mapKpa  = std::clamp(32.0 + loadWave * 118.0, 20.0, 220.0);
    const double mafGs   = std::clamp(3.2 + (rpm / 1000.0) * (mapKpa / 35.0) * 3.8, 0.0, 250.0);
    const double timing  = std::clamp(11.0 + 18.0 * (1.0 - loadWave * 0.4) + 2.0 * std::sin(t), -10.0, 45.0);
    const double stft1   = 2.3 * std::sin(t * 0.9) - 0.8;
    const double ltft1   = 3.1 + 0.4 * std::sin(t * 0.05);
    const double volt    = 14.15 + 0.12 * std::sin(t * 1.4);
    const double fuelPct = std::max(5.0, 74.0 - t * 0.005);
    const double oilTemp = coolant + 6.5;

    if (pid == "00") return "41 00 BE 3F A8 13"; // Supported PIDs 01-20
    if (pid == "20") return "41 20 80 05 A0 11"; // Supported PIDs 21-40 (21,2F,31,33,40)
    if (pid == "40") return "41 40 7A 00 00 10"; // Supported PIDs 41-60 (42,44,45,46,5C)
    if (pid == "01") {
        // MIL on if DTCs not cleared (2 stored DTCs -> 0x82); spark ignition readiness bitmask.
        const int byteA = m_dtcsCleared ? 0x00 : 0x82;
        // B: Misfire/Fuel/Comp supported & complete (0x07)
        // C: Cat, EVAP, O2, O2 Heater, EGR supported (0xE5)
        // D: EVAP incomplete after reset (0x04) if cleared, else all complete (0x00)
        const int byteD = m_dtcsCleared ? 0x24 : 0x04;
        return "41 01 " + hexByte(byteA) + " 07 E5 " + hexByte(byteD);
    }
    if (pid == "04") return "41 04 " + hexByte(static_cast<int>(loadPct * 255.0 / 100.0));
    if (pid == "05") return "41 05 " + hexByte(static_cast<int>(coolant + 40.0));
    if (pid == "06") return "41 06 " + hexByte(static_cast<int>((stft1 + 100.0) * 128.0 / 100.0));
    if (pid == "07") return "41 07 " + hexByte(static_cast<int>((ltft1 + 100.0) * 128.0 / 100.0));
    if (pid == "0B") return "41 0B " + hexByte(static_cast<int>(mapKpa));
    if (pid == "0C") return "41 0C " + hexWord(static_cast<int>(rpm * 4.0));
    if (pid == "0D") return "41 0D " + hexByte(static_cast<int>(speed));
    if (pid == "0E") return "41 0E " + hexByte(static_cast<int>((timing + 64.0) * 2.0));
    if (pid == "0F") return "41 0F " + hexByte(static_cast<int>(intakeT + 40.0));
    if (pid == "10") return "41 10 " + hexWord(static_cast<int>(mafGs * 100.0));
    if (pid == "11") return "41 11 " + hexByte(static_cast<int>(throttle * 255.0 / 100.0));
    if (pid == "14") {
        int o2v = static_cast<int>((0.45 + 0.35 * std::sin(t * 3.2)) * 200.0);
        return "41 14 " + hexByte(o2v) + " 80";
    }
    if (pid == "1F") return "41 1F " + hexWord(static_cast<int>(t) + 120);
    if (pid == "21") return "41 21 " + hexWord(m_dtcsCleared ? 0 : 42);
    if (pid == "2F") return "41 2F " + hexByte(static_cast<int>(fuelPct * 255.0 / 100.0));
    if (pid == "33") return "41 33 " + hexByte(101);
    if (pid == "42") return "41 42 " + hexWord(static_cast<int>(volt * 1000.0));
    if (pid == "44") return "41 44 " + hexWord(32768); // Lambda 1.00
    if (pid == "46") return "41 46 " + hexByte(22 + 40);
    if (pid == "5C") return "41 5C " + hexByte(static_cast<int>(oilTemp + 40.0));
    return "NO DATA";
}

std::string SimulatorTransport::handleMode02(const std::string& pid) {
    if (m_dtcsCleared) return "NO DATA";
    if (pid == "02") return "42 02 00 01 71"; // Freeze frame caused by P0171
    if (pid == "04") return "42 04 00 7A";    // 47.8% load
    if (pid == "05") return "42 05 00 81";    // 89 C coolant
    if (pid == "06") return "42 06 00 94";    // +15.6% STFT
    if (pid == "07") return "42 07 00 9A";    // +20.3% LTFT
    if (pid == "0B") return "42 0B 00 44";    // 68 kPa MAP
    if (pid == "0C") return "42 0C 00 24 B8"; // 2350 RPM
    if (pid == "0D") return "42 0D 00 4C";    // 76 km/h
    if (pid == "11") return "42 11 00 46";    // 27.5% throttle
    return "NO DATA";
}

std::string SimulatorTransport::handleMode09(const std::string& pid) {
    if (pid == "02") {
        // ISO-TP multi-frame VIN: "JT2BF22K1W0123456"
        return "014\r"
               "0: 49 02 01 4A 54 32\r"
               "1: 42 46 32 32 4B 31 57\r"
               "2: 30 31 32 33 34 35 36";
    }
    if (pid == "0A") {
        // ECU Name: "ECM-EngineControl\0\0\0"
        return "017\r"
               "0: 49 0A 01 45 43 4D\r"
               "1: 2D 45 6E 67 69 6E 65\r"
               "2: 43 6F 6E 74 72 6F 6C\r"
               "3: 00 00 00";
    }
    return "NO DATA";
}

bool SimulatorTransport::exchange(const std::string& command, std::string& response, int) {
    if (!m_open) {
        m_lastError = "Simulator is not open";
        return false;
    }

    // Small realistic bus latency (~12 ms) so UI poll rate feels authentic.
    std::this_thread::sleep_for(std::chrono::milliseconds(12));

    const std::string cmd = upperClean(command);
    if (cmd == "ATZ") {
        m_echo = true;
        m_spaces = true;
        response = "ELM327 v1.5 (Simulator)";
        return true;
    }
    if (cmd == "ATI")   { response = "ELM327 v1.5 (Simulator)"; return true; }
    if (cmd == "ATE0")  { m_echo = false; response = "OK"; return true; }
    if (cmd == "ATE1")  { m_echo = true;  response = "OK"; return true; }
    if (cmd == "ATL0" || cmd == "ATL1" || cmd == "ATH0" || cmd == "ATH1" ||
        cmd == "ATAT1" || cmd == "ATAT2" || cmd.rfind("ATSP", 0) == 0 ||
        cmd.rfind("ATST", 0) == 0) {
        response = "OK";
        return true;
    }
    if (cmd == "ATS0")  { m_spaces = false; response = "OK"; return true; }
    if (cmd == "ATS1")  { m_spaces = true;  response = "OK"; return true; }
    if (cmd == "ATDP")  { response = "AUTO, ISO 15765-4 (CAN 11/500)"; return true; }
    if (cmd == "ATDPN") { response = "A6"; return true; }
    if (cmd == "ATRV") {
        double v = 14.15 + 0.1 * std::sin(elapsedSec() * 1.2);
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%.1fV", v);
        response = buf;
        return true;
    }

    // OBD Modes
    if (cmd.rfind("01", 0) == 0 && cmd.size() >= 4) {
        response = handleMode01(cmd.substr(2, 2));
        return true;
    }
    if (cmd.rfind("02", 0) == 0 && cmd.size() >= 4) {
        response = handleMode02(cmd.substr(2, 2));
        return true;
    }
    if (cmd == "03") {
        // Stored DTCs: P0171 (01 71) and P0300 (03 00)
        response = m_dtcsCleared ? "43 00" : "43 02 01 71 03 00";
        return true;
    }
    if (cmd == "04") {
        m_dtcsCleared = true;
        response = "44";
        return true;
    }
    if (cmd == "07") {
        // Pending DTC: P0420 (04 20)
        response = m_dtcsCleared ? "47 00" : "47 01 04 20";
        return true;
    }
    if (cmd == "0A") {
        // Permanent DTC: P0171
        response = "4A 01 01 71";
        return true;
    }
    if (cmd.rfind("09", 0) == 0 && cmd.size() >= 4) {
        response = handleMode09(cmd.substr(2, 2));
        return true;
    }

    response = "?";
    return true;
}

std::string SimulatorTransport::description() const {
    return "Built-in OBD-II Simulator (ELM327 v1.5)";
}

std::string SimulatorTransport::lastError() const {
    return m_lastError;
}

} // namespace elm
