#pragma once

#include "ObdTypes.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace elm {

enum class AlertLevel : uint8_t {
    Ok = 0,
    Warning = 1,
    Danger = 2
};

enum class MonitorPreset : uint8_t {
    DieselBreakIn = 0, // Freshly rebuilt 3.0L Turbo Diesel (conservative RPM/temp/boost)
    DieselNormal  = 1, // Normal Turbo Diesel
    PetrolStd     = 2  // Standard Petrol / Gasoline
};

struct MonitorRule {
    uint8_t     pid{0};
    std::string name;
    std::string unit;
    int         decimals{1};
    bool        enabled{true};
    double      minRange{0.0};
    double      maxRange{100.0};
    bool        hasLow{false};
    double      lowWarn{0.0};
    double      lowDanger{0.0};
    bool        hasHigh{false};
    double      highWarn{0.0};
    double      highDanger{0.0};
};

struct MonitorRuntimeState {
    bool        hasValue{false};
    double      lastValue{0.0};
    AlertLevel  currentLevel{AlertLevel::Ok};
    AlertLevel  latchedLevel{AlertLevel::Ok};
    double      latchedValue{0.0};
    std::string currentReason;
    std::string latchedReason;
};

struct AlertEvent {
    std::string timestamp;
    uint8_t     pid{0};
    AlertLevel  level{AlertLevel::Ok};
    std::string message;
};

// Manages configurable sensor ranges, low/high warning & danger thresholds,
// live evaluation, latched peak/min alerts, presets, and JSON persistence.
class MonitorConfig {
public:
    MonitorConfig();

    void applyPreset(MonitorPreset preset);
    static const char* presetName(MonitorPreset p);

    bool loadFromFile(const std::string& path);
    bool saveToFile(const std::string& path) const;

    const std::vector<MonitorRule>& rules() const { return m_rules; }
    std::vector<MonitorRule>&       rules()       { return m_rules; }
    const MonitorRule* findRule(uint8_t pid) const;
    MonitorRule*       findRule(uint8_t pid);

    // Add a new monitor rule for any PID from ObdDecoder::pidCatalog() (returns index, or existing index).
    int  addRuleForPid(uint8_t pid);
    bool removeRule(size_t index);

    // Evaluates a batch of live samples, updates runtime/latched states, and appends any
    // newly triggered Warning/Danger transitions into `newEvents`.
    void evaluate(const std::vector<LiveSample>& samples,
                  std::vector<AlertEvent>& newEvents);

    // Also evaluate adapter battery voltage (ATRV) when ECU PID 0x42 isn't polled yet.
    void evaluateBatteryVoltage(double volts, std::vector<AlertEvent>& newEvents);

    const MonitorRuntimeState* runtimeState(uint8_t pid) const;
    void acknowledgeLatched();
    void resetRuntime();

    // Highest severity across all enabled monitors (active or latched).
    AlertLevel highestActiveLevel(std::string* summaryOut = nullptr) const;
    AlertLevel highestLatchedLevel(std::string* summaryOut = nullptr) const;

private:
    AlertLevel evaluateOne(const MonitorRule& rule, double val, std::string& reasonOut) const;
    void applySampleToRule(const MonitorRule& rule, double val, std::vector<AlertEvent>& newEvents);

    std::vector<MonitorRule>                       m_rules;
    std::unordered_map<uint8_t, MonitorRuntimeState> m_runtime;
};

} // namespace elm
