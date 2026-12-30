#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace elm {

enum class DtcStatus : uint8_t {
    Stored,     // Mode 03
    Pending,    // Mode 07
    Permanent   // Mode 0A
};

struct DtcCode {
    std::string code;         // e.g. "P0171"
    DtcStatus   status{DtcStatus::Stored};
    std::string description;
};

struct PidDefinition {
    uint8_t     pid{0};
    std::string id;           // e.g. "RPM", "COOLANT"
    std::string name;         // e.g. "Engine RPM"
    std::string unit;         // e.g. "rpm", "C", "km/h"
    double      minVal{0.0};
    double      maxVal{100.0};
    double      warnVal{0.0};
    double      dangerVal{0.0};
    bool        hasZones{false};
    int         decimals{1};
};

struct LiveSample {
    uint8_t     pid{0};
    std::string id;
    std::string name;
    std::string unit;
    double      value{0.0};
    double      minSeen{0.0};
    double      maxSeen{0.0};
    double      timestampSec{0.0};
    bool        valid{false};
};

struct FreezeFrameItem {
    std::string name;
    std::string valueStr;
    std::string unit;
};

struct FreezeFrame {
    std::string                  triggerDtc;
    std::string                  triggerDesc;
    std::vector<FreezeFrameItem> items;
};

struct ReadinessMonitor {
    std::string name;
    bool        supported{false};
    bool        complete{false};
};

struct ReadinessReport {
    bool                          milOn{false};
    int                           dtcCount{0};
    bool                          compressionIgnition{false};
    std::vector<ReadinessMonitor> monitors;
};

struct VehicleInfo {
    std::string adapterId;      // ATI
    std::string protocol;       // ATDP
    std::string vin;            // 09 02
    std::string ecuName;        // 09 0A
    double      batteryVolts{0.0};
    bool        hasBatteryVolts{false};
    bool        ecuResponding{false};
    std::string ecuStatusDetail;
    std::vector<uint8_t> supportedPids;
};

inline const char* dtcStatusName(DtcStatus s) {
    switch (s) {
        case DtcStatus::Stored:    return "Stored";
        case DtcStatus::Pending:   return "Pending";
        case DtcStatus::Permanent: return "Permanent";
    }
    return "Unknown";
}

} // namespace elm
