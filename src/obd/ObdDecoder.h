#pragma once

#include "ObdTypes.h"
#include <cstdint>
#include <string>
#include <vector>

namespace elm {

// Stateless SAE J1979 / ISO 15765-4 / ELM327 response parser & PID formula engine.
class ObdDecoder {
public:
    // Catalog of supported standard Mode 01 PIDs with display metadata & gauge ranges.
    static const std::vector<PidDefinition>& pidCatalog();
    static const PidDefinition* findPid(uint8_t pid);

    // Strips ELM327 chatter ("SEARCHING...", echoes, CR/LF) and reassembles ISO-TP
    // multi-frame responses ("0: ...", "1: ...") into a flat payload byte vector.
    static std::vector<uint8_t> parseResponseBytes(const std::string& raw,
                                                   uint8_t expectedService,
                                                   int expectedPid = -1);

    // Decodes a 4-byte supported-PID bitmask (Mode 01 PIDs 00/20/40/60) into PID numbers.
    static std::vector<uint8_t> decodeSupportedPids(uint8_t basePid,
                                                    const std::vector<uint8_t>& dataBytes);

    // Decodes a single Mode 01 or Mode 02 PID data payload (bytes AFTER service & pid).
    static bool decodePidValue(uint8_t pid, const std::vector<uint8_t>& dataBytes, double& outVal);

    // Decodes Mode 01 PID 01 (4 bytes) into MIL, DTC count, and readiness monitor table.
    static bool decodeReadiness(const std::vector<uint8_t>& dataBytes, ReadinessReport& out);

    // Unpacks a 2-byte SAE J2012 DTC (e.g. 0x01, 0x71 -> "P0171"). Returns empty if 00 00.
    static std::string decodeDtcPair(uint8_t b0, uint8_t b1);

    // Parses Mode 03 (0x43), Mode 07 (0x47), or Mode 0A (0x4A) DTC list.
    static std::vector<DtcCode> decodeDtcResponse(const std::string& raw, DtcStatus status);

    // Parses Mode 09 PID 02 (VIN) or PID 0A (ECU name) ASCII payload.
    static std::string decodeMode09Ascii(const std::string& raw, uint8_t pid);

    // Parses ELM327 ATRV reply (e.g. "14.2V") into volts.
    static bool parseBatteryVoltage(const std::string& raw, double& volts);

    // Detects ISO 14229 / SAE J1979 Negative Response ("7F <sid> <nrc>") and returns a
    // human-readable explanation if present (returns false if reply is not a 7F rejection).
    static bool decodeNegativeResponse(const std::string& raw,
                                       uint8_t& outSid,
                                       uint8_t& outNrc,
                                       std::string& outExplanation);

    // Trims whitespace & collapses CR/LF for clean display of AT replies.
    static std::string cleanAtReply(const std::string& raw);
};

} // namespace elm
