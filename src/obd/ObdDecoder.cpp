#include "ObdDecoder.h"
#include "DtcDatabase.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace elm {

namespace {

bool isHexDigit(char c) {
    return std::isxdigit(static_cast<unsigned char>(c)) != 0;
}

uint8_t hexVal(char c) {
    if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
    if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(c - 'A' + 10);
    if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(c - 'a' + 10);
    return 0;
}

std::vector<std::string> splitLines(const std::string& raw) {
    std::vector<std::string> lines;
    std::string cur;
    for (char c : raw) {
        if (c == '\r' || c == '\n') {
            if (!cur.empty()) {
                lines.push_back(cur);
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool parseHexLine(const std::string& line, std::vector<uint8_t>& outBytes) {
    std::string s = trim(line);
    if (s.empty()) return false;

    // Strip ISO-TP frame index prefix like "0: " or "1:"
    if (s.size() >= 2 && isHexDigit(s[0]) && s[1] == ':') {
        s = trim(s.substr(2));
    }

    // Collect only hex digits; bail if line contains non-hex letters (e.g. "NO DATA", "SEARCHING...")
    std::string hex;
    hex.reserve(s.size());
    for (char c : s) {
        if (std::isspace(static_cast<unsigned char>(c))) continue;
        if (!isHexDigit(c)) return false;
        hex.push_back(c);
    }
    // Single 3-hex-digit ISO-TP byte-count header line like "014" — skip cleanly.
    if (hex.size() == 3) return false;
    if (hex.empty() || (hex.size() % 2) != 0) return false;

    for (size_t i = 0; i < hex.size(); i += 2) {
        outBytes.push_back(static_cast<uint8_t>((hexVal(hex[i]) << 4) | hexVal(hex[i + 1])));
    }
    return true;
}

} // namespace

const std::vector<PidDefinition>& ObdDecoder::pidCatalog() {
    static const std::vector<PidDefinition> kPids = {
        {0x0C, "RPM",     "Engine RPM",             "rpm",   0.0,   7000.0,  5500.0,  6300.0, true,  0},
        {0x0D, "SPEED",   "Vehicle Speed",          "km/h",  0.0,    200.0,   130.0,   160.0, true,  0},
        {0x05, "COOLANT", "Coolant Temperature",    "C",   -20.0,    125.0,   102.0,   112.0, true,  1},
        {0x04, "LOAD",    "Calculated Engine Load", "%",     0.0,    100.0,    80.0,    92.0, true,  1},
        {0x11, "THROTTLE","Throttle Position",      "%",     0.0,    100.0,    85.0,    95.0, false, 1},
        {0x49, "PEDAL_D", "Accelerator Pedal D",    "%",     0.0,    100.0,    85.0,    95.0, false, 1},
        {0x4A, "PEDAL_E", "Accelerator Pedal E",    "%",     0.0,    100.0,    85.0,    95.0, false, 1},
        {0x0B, "MAP",     "Intake Manifold Press.", "kPa",   0.0,    255.0,   180.0,   220.0, true,  0},
        {0x23, "RAIL_P",  "Fuel Rail Gauge Press.", "kPa",   0.0, 180000.0,140000.0,165000.0, true,  0},
        {0x2C, "EGR_CMD", "Commanded EGR",          "%",     0.0,    100.0,     0.0,     0.0, false, 1},
        {0x2D, "EGR_ERR", "EGR Error",              "%",  -100.0,    100.0,     0.0,     0.0, false, 1},
        {0x10, "MAF",     "Mass Air Flow",          "g/s",   0.0,    250.0,     0.0,     0.0, false, 2},
        {0x0F, "IAT",     "Intake Air Temp",        "C",   -20.0,    100.0,    55.0,    70.0, true,  1},
        {0x0E, "TIMING",  "Timing Advance",         "deg", -20.0,     60.0,     0.0,     0.0, false, 1},
        {0x06, "STFT1",   "Short Term Fuel Trim B1","%",   -25.0,     25.0,    15.0,    20.0, false, 1},
        {0x07, "LTFT1",   "Long Term Fuel Trim B1", "%",   -25.0,     25.0,    15.0,    20.0, false, 1},
        {0x08, "STFT2",   "Short Term Fuel Trim B2","%",   -25.0,     25.0,    15.0,    20.0, false, 1},
        {0x09, "LTFT2",   "Long Term Fuel Trim B2", "%",   -25.0,     25.0,    15.0,    20.0, false, 1},
        {0x42, "VOLT",    "Control Module Voltage", "V",     9.0,     16.0,    12.0,    15.2, false, 2},
        {0x2F, "FUEL",    "Fuel Tank Level",        "%",     0.0,    100.0,     0.0,     0.0, false, 1},
        {0x14, "O2B1S1",  "O2 Sensor B1S1 Voltage", "V",     0.0,      1.2,     0.0,     0.0, false, 3},
        {0x33, "BARO",    "Barometric Pressure",    "kPa",  60.0,    115.0,     0.0,     0.0, false, 0},
        {0x44, "LAMBDA",  "Commanded Equiv. Ratio", "λ",     0.5,      1.5,     0.0,     0.0, false, 3},
        {0x46, "AMBIENT", "Ambient Air Temp",       "C",   -20.0,     60.0,     0.0,     0.0, false, 1},
        {0x5C, "OILTEMP", "Engine Oil Temp",        "C",   -20.0,    145.0,   115.0,   130.0, true,  1},
        {0x1F, "RUNTIME", "Run Time Since Start",   "s",     0.0,   7200.0,     0.0,     0.0, false, 0},
        {0x21, "MILDIST", "Distance With MIL On",   "km",    0.0,  10000.0,     0.0,     0.0, false, 0},
        {0x30, "WARMUPS", "Warm-ups Since Clear",   "cnt",   0.0,    255.0,     0.0,     0.0, false, 0},
        {0x31, "CLRDIST", "Distance Since Clear",   "km",    0.0,  65535.0,     0.0,     0.0, false, 0}
    };
    return kPids;
}

const PidDefinition* ObdDecoder::findPid(uint8_t pid) {
    for (const auto& p : pidCatalog()) {
        if (p.pid == pid) return &p;
    }
    return nullptr;
}

std::vector<uint8_t> ObdDecoder::parseResponseBytes(const std::string& raw,
                                                    uint8_t expectedService,
                                                    int expectedPid) {
    const auto lines = splitLines(raw);
    std::vector<uint8_t> stream;

    bool multiFrame = false;
    size_t isoTpTotalLen = 0;
    for (const auto& line : lines) {
        std::string t = trim(line);
        if (t.size() == 3 && isHexDigit(t[0]) && isHexDigit(t[1]) && isHexDigit(t[2])) {
            isoTpTotalLen = static_cast<size_t>((hexVal(t[0]) << 8) | (hexVal(t[1]) << 4) | hexVal(t[2]));
        }
        if (t.size() >= 2 && isHexDigit(t[0]) && t[1] == ':') {
            multiFrame = true;
        }
    }

    if (multiFrame) {
        // Reassemble ISO-TP indexed frames (0:, 1:, 2:, ...) and trim trailing CAN padding
        // using the 3-hex-digit ISO-TP byte length header when present (e.g. "00A" = 10 bytes).
        for (const auto& line : lines) {
            std::string t = trim(line);
            if (t.size() >= 2 && isHexDigit(t[0]) && t[1] == ':') {
                parseHexLine(t, stream);
            }
        }
        if (isoTpTotalLen > 0 && stream.size() > isoTpTotalLen) {
            stream.resize(isoTpTotalLen);
        }
    } else {
        for (const auto& line : lines) {
            std::vector<uint8_t> row;
            if (!parseHexLine(line, row)) continue;
            // Find matching service header in this response line
            for (size_t i = 0; i < row.size(); ++i) {
                if (row[i] == expectedService) {
                    if (expectedPid < 0 || (i + 1 < row.size() && row[i + 1] == static_cast<uint8_t>(expectedPid))) {
                        stream.insert(stream.end(), row.begin() + static_cast<ptrdiff_t>(i), row.end());
                        break;
                    }
                }
            }
            if (!stream.empty()) break; // take primary ECU reply
        }
    }

    if (stream.empty()) return {};

    // Locate expectedService (and expectedPid if specified) inside stream and return payload AFTER them.
    for (size_t i = 0; i < stream.size(); ++i) {
        if (stream[i] != expectedService) continue;
        if (expectedPid >= 0) {
            if (i + 1 < stream.size() && stream[i + 1] == static_cast<uint8_t>(expectedPid)) {
                return std::vector<uint8_t>(stream.begin() + static_cast<ptrdiff_t>(i + 2), stream.end());
            }
        } else {
            return std::vector<uint8_t>(stream.begin() + static_cast<ptrdiff_t>(i + 1), stream.end());
        }
    }
    return {};
}

std::vector<uint8_t> ObdDecoder::decodeSupportedPids(uint8_t basePid,
                                                     const std::vector<uint8_t>& dataBytes) {
    std::vector<uint8_t> supported;
    if (dataBytes.size() < 4) return supported;
    for (int byteIdx = 0; byteIdx < 4; ++byteIdx) {
        uint8_t b = dataBytes[static_cast<size_t>(byteIdx)];
        for (int bit = 0; bit < 8; ++bit) {
            if (b & (0x80u >> bit)) {
                uint8_t pid = static_cast<uint8_t>(basePid + byteIdx * 8 + bit + 1);
                supported.push_back(pid);
            }
        }
    }
    return supported;
}

bool ObdDecoder::decodePidValue(uint8_t pid, const std::vector<uint8_t>& d, double& outVal) {
    auto A = [&]() -> double { return d.size() >= 1 ? static_cast<double>(d[0]) : 0.0; };
    auto B = [&]() -> double { return d.size() >= 2 ? static_cast<double>(d[1]) : 0.0; };

    switch (pid) {
        case 0x04: // Calculated engine load (%)
        case 0x11: // Throttle position (%)
        case 0x2C: // Commanded EGR (%)
        case 0x2F: // Fuel tank level (%)
        case 0x49: // Accelerator pedal position D (%)
        case 0x4A: // Accelerator pedal position E (%)
            if (d.size() < 1) return false;
            outVal = A() * 100.0 / 255.0;
            return true;

        case 0x05: // Engine coolant temp (C)
        case 0x0F: // Intake air temp (C)
        case 0x46: // Ambient air temp (C)
        case 0x5C: // Engine oil temp (C)
            if (d.size() < 1) return false;
            outVal = A() - 40.0;
            return true;

        case 0x06: // STFT Bank 1 (%)
        case 0x07: // LTFT Bank 1 (%)
        case 0x08: // STFT Bank 2 (%)
        case 0x09: // LTFT Bank 2 (%)
        case 0x2D: // EGR Error (%)
            if (d.size() < 1) return false;
            outVal = (A() - 128.0) * 100.0 / 128.0;
            return true;

        case 0x0B: // Intake MAP (kPa)
        case 0x0D: // Vehicle speed (km/h)
        case 0x30: // Warm-ups since codes cleared
        case 0x33: // Barometric pressure (kPa)
            if (d.size() < 1) return false;
            outVal = A();
            return true;

        case 0x23: // Fuel Rail Gauge Pressure (diesel/GDI, kPa)
            if (d.size() < 2) return false;
            outVal = (A() * 256.0 + B()) * 10.0;
            return true;

        case 0x0C: // Engine RPM
            if (d.size() < 2) return false;
            outVal = (A() * 256.0 + B()) / 4.0;
            return true;

        case 0x0E: // Timing advance (deg before TDC)
            if (d.size() < 1) return false;
            outVal = (A() / 2.0) - 64.0;
            return true;

        case 0x10: // MAF air flow rate (g/s)
            if (d.size() < 2) return false;
            outVal = (A() * 256.0 + B()) / 100.0;
            return true;

        case 0x14: case 0x15: case 0x16: case 0x17:
        case 0x18: case 0x19: case 0x1A: case 0x1B: // O2 Sensor Voltage (V)
            if (d.size() < 1) return false;
            outVal = A() / 200.0;
            return true;

        case 0x1F: // Run time since engine start (s)
        case 0x21: // Distance traveled with MIL on (km)
        case 0x31: // Distance traveled since codes cleared (km)
            if (d.size() < 2) return false;
            outVal = A() * 256.0 + B();
            return true;

        case 0x42: // Control module voltage (V)
            if (d.size() < 2) return false;
            outVal = (A() * 256.0 + B()) / 1000.0;
            return true;

        case 0x44: // Commanded Air-Fuel Equivalence Ratio (lambda)
            if (d.size() < 2) return false;
            outVal = (A() * 256.0 + B()) * (2.0 / 65536.0);
            return true;

        default:
            return false;
    }
}

bool ObdDecoder::decodeReadiness(const std::vector<uint8_t>& d, ReadinessReport& out) {
    if (d.size() < 4) return false;
    out.monitors.clear();
    out.milOn = (d[0] & 0x80) != 0;
    out.dtcCount = static_cast<int>(d[0] & 0x7F);
    out.compressionIgnition = (d[1] & 0x08) != 0;

    // Continuous monitors in byte B (bits 0..2 = availability, bits 4..6 = INCOMPLETE flag)
    auto addMon = [&](const char* name, bool avail, bool incomplete) {
        out.monitors.push_back({name, avail, avail && !incomplete});
    };

    addMon("Misfire",                  (d[1] & 0x01) != 0, (d[1] & 0x10) != 0);
    addMon("Fuel System",              (d[1] & 0x02) != 0, (d[1] & 0x20) != 0);
    addMon("Comprehensive Components", (d[1] & 0x04) != 0, (d[1] & 0x40) != 0);

    // Non-continuous monitors in byte C (availability) and byte D (1 = incomplete, 0 = complete)
    static const char* kSparkNames[8] = {
        "Catalyst",
        "Heated Catalyst",
        "Evaporative (EVAP) System",
        "Secondary Air System",
        "A/C Refrigerant",
        "Oxygen Sensor",
        "Oxygen Sensor Heater",
        "EGR / VVT System"
    };
    static const char* kDieselNames[8] = {
        "NMHC Catalyst",
        "NOx / SCR Monitor",
        "Reserved",
        "Boost Pressure",
        "Reserved",
        "Exhaust Gas Sensor",
        "PM Filter Monitor",
        "EGR / VVT System"
    };

    const char** names = out.compressionIgnition ? kDieselNames : kSparkNames;
    for (int bit = 0; bit < 8; ++bit) {
        if (std::string(names[bit]) == "Reserved") continue;
        bool avail = (d[2] & (1u << bit)) != 0;
        bool incomp = (d[3] & (1u << bit)) != 0;
        addMon(names[bit], avail, incomp);
    }
    return true;
}

std::string ObdDecoder::decodeDtcPair(uint8_t b0, uint8_t b1) {
    if (b0 == 0 && b1 == 0) return {};
    static const char kPrefix[4] = {'P', 'C', 'B', 'U'};
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%c%X%X%02X",
                  kPrefix[(b0 >> 6) & 0x03],
                  (b0 >> 4) & 0x03,
                  b0 & 0x0F,
                  b1);
    return buf;
}

std::vector<DtcCode> ObdDecoder::decodeDtcResponse(const std::string& raw, DtcStatus status) {
    uint8_t service = 0x43;
    if (status == DtcStatus::Pending)   service = 0x47;
    if (status == DtcStatus::Permanent) service = 0x4A;

    std::vector<uint8_t> payload = parseResponseBytes(raw, service, -1);
    std::vector<DtcCode> out;
    if (payload.empty()) return out;

    // CAN (ISO 15765-4) responses start with a 1-byte DTC count before pairs; legacy ISO 9141/KWP
    // responses omit the count byte (even number of bytes, typically 6 bytes padded with 00).
    size_t startIdx = 0;
    size_t maxPairs = payload.size() / 2;
    if ((payload.size() % 2) == 1) {
        startIdx = 1;
        maxPairs = std::min<size_t>(payload[0], (payload.size() - 1) / 2);
    } else if (payload.size() >= 3 && payload[0] > 0 && payload[0] <= 20 &&
               (1 + static_cast<size_t>(payload[0]) * 2) <= payload.size()) {
        // Multi-frame CAN response with trailing zero padding (even byte length)
        bool trailingZeros = true;
        for (size_t k = 1 + static_cast<size_t>(payload[0]) * 2; k < payload.size(); ++k) {
            if (payload[k] != 0x00) { trailingZeros = false; break; }
        }
        if (trailingZeros) {
            startIdx = 1;
            maxPairs = payload[0];
        }
    } else if (payload.size() >= 2 && payload[0] == 0x00 && payload[1] == 0x00) {
        return out;
    }

    size_t decodedPairs = 0;
    for (size_t i = startIdx; i + 1 < payload.size() && decodedPairs < maxPairs; i += 2, ++decodedPairs) {
        std::string code = decodeDtcPair(payload[i], payload[i + 1]);
        if (code.empty()) continue;
        // Deduplicate
        bool seen = false;
        for (const auto& existing : out) {
            if (existing.code == code) { seen = true; break; }
        }
        if (!seen) {
            out.push_back({code, status, DtcDatabase::lookup(code)});
        }
    }
    return out;
}

std::string ObdDecoder::decodeMode09Ascii(const std::string& raw, uint8_t pid) {
    std::vector<uint8_t> payload = parseResponseBytes(raw, 0x49, pid);
    if (payload.empty()) return {};

    // First payload byte on CAN Mode 09 is the message count (typically 0x01).
    size_t start = 0;
    if (payload.size() > 1 && payload[0] <= 0x05) start = 1;

    std::string text;
    for (size_t i = start; i < payload.size(); ++i) {
        uint8_t b = payload[i];
        if (b >= 0x20 && b <= 0x7E) {
            text.push_back(static_cast<char>(b));
        }
    }
    return trim(text);
}

bool ObdDecoder::parseBatteryVoltage(const std::string& raw, double& volts) {
    std::string s = cleanAtReply(raw);
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || v <= 0.0 || v > 40.0) return false;
    volts = v;
    return true;
}

bool ObdDecoder::decodeNegativeResponse(const std::string& raw,
                                        uint8_t& outSid,
                                        uint8_t& outNrc,
                                        std::string& outExplanation) {
    auto bytes = parseResponseBytes(raw, 0x7F, -1);
    if (bytes.size() < 2) return false;
    outSid = bytes[0];
    outNrc = bytes[1];

    const char* desc = "ECU rejected request";
    switch (outNrc) {
        case 0x10: desc = "General Reject"; break;
        case 0x11: desc = "Service Not Supported by ECU"; break;
        case 0x12: desc = "Sub-Function Not Supported"; break;
        case 0x13: desc = "Incorrect Message Length or Format"; break;
        case 0x21: desc = "ECU Busy — Retry Request"; break;
        case 0x22:
            desc = (outSid == 0x04)
                ? "Conditions Not Correct — turn engine OFF with ignition ON, then retry"
                : "Conditions Not Correct";
            break;
        case 0x24: desc = "Request Sequence Error"; break;
        case 0x31: desc = "Request Out of Range"; break;
        case 0x33: desc = "Security Access Denied"; break;
        case 0x78: desc = "Response Pending"; break;
        default: break;
    }

    char buf[160];
    std::snprintf(buf, sizeof(buf), "NRC 0x%02X (service 0x%02X): %s", outNrc, outSid, desc);
    outExplanation = buf;
    return true;
}

std::string ObdDecoder::cleanAtReply(const std::string& raw) {
    std::string out;
    for (const auto& line : splitLines(raw)) {
        std::string t = trim(line);
        if (t.empty()) continue;
        if (t == "SEARCHING...") continue;
        if (!out.empty()) out += " | ";
        out += t;
    }
    return out;
}

} // namespace elm
