#include "MonitorConfig.h"
#include "ObdDecoder.h"

#include <j/config/Json.h>
#include <j/core/Log.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>

namespace elm {

namespace {

std::string nowClockStr() {
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
    localtime_r(&tt, &tmBuf);
    char buf[16];
    std::strftime(buf, sizeof(buf), "%H:%M:%S", &tmBuf);
    return buf;
}

std::string fmtVal(double v, int dec) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", dec, v);
    return buf;
}

} // namespace

MonitorConfig::MonitorConfig() {
    applyPreset(MonitorPreset::DieselBreakIn);
}

const char* MonitorConfig::presetName(MonitorPreset p) {
    switch (p) {
        case MonitorPreset::DieselBreakIn: return "Diesel Break-In (3.0L Turbo)";
        case MonitorPreset::DieselNormal:  return "Diesel Normal (Turbo Diesel)";
        case MonitorPreset::PetrolStd:     return "Petrol / Gasoline Standard";
    }
    return "Custom";
}

void MonitorConfig::applyPreset(MonitorPreset preset) {
    m_rules.clear();
    m_runtime.clear();

    if (preset == MonitorPreset::DieselBreakIn) {
        // Conservative ranges for a freshly rebuilt 3.0L WEAT / turbo diesel during break-in
        m_rules = {
            {0x05, "Coolant Temperature",    "C",    1, true,  0.0,   120.0, false,   0.0,   0.0, true,    96.0,   104.0},
            {0x0C, "Engine RPM",             "rpm",  0, true,  0.0,  5000.0, false,   0.0,   0.0, true,  3200.0,  3800.0},
            {0x0B, "Intake MAP (Boost)",     "kPa",  0, true,  0.0,   255.0, false,   0.0,   0.0, true,   205.0,   230.0},
            {0x23, "Fuel Rail Pressure",     "kPa",  0, true,  0.0,170000.0, false,   0.0,   0.0, true,145000.0,160000.0},
            {0x42, "Battery / ECU Voltage",  "V",    2, true,  9.0,    16.0, true,   12.3,  11.7, true,    14.8,    15.3},
            {0x04, "Calculated Engine Load", "%",    1, true,  0.0,   100.0, false,   0.0,   0.0, true,    82.0,    93.0},
            {0x0F, "Intake Air Temp",        "C",    1, true, -10.0,   90.0, false,   0.0,   0.0, true,    58.0,    72.0},
            {0x0D, "Vehicle Speed",          "km/h", 0, true,  0.0,   180.0, false,   0.0,   0.0, true,   115.0,   135.0},
            {0x49, "Accelerator Pedal D",    "%",    1, false, 0.0,   100.0, false,   0.0,   0.0, false,   90.0,    98.0},
            {0x2C, "Commanded EGR",          "%",    1, false, 0.0,   100.0, false,   0.0,   0.0, false,   90.0,    98.0},
            {0x10, "Mass Air Flow",          "g/s",  2, false, 0.0,   250.0, false,   0.0,   0.0, false,  200.0,   230.0},
            {0x5C, "Engine Oil Temp",        "C",    1, true,  0.0,   145.0, false,   0.0,   0.0, true,   112.0,   125.0}
        };
    } else if (preset == MonitorPreset::DieselNormal) {
        m_rules = {
            {0x05, "Coolant Temperature",    "C",    1, true,  0.0,   120.0, false,   0.0,   0.0, true,   100.0,   108.0},
            {0x0C, "Engine RPM",             "rpm",  0, true,  0.0,  5000.0, false,   0.0,   0.0, true,  4000.0,  4500.0},
            {0x0B, "Intake MAP (Boost)",     "kPa",  0, true,  0.0,   255.0, false,   0.0,   0.0, true,   220.0,   242.0},
            {0x23, "Fuel Rail Pressure",     "kPa",  0, true,  0.0,180000.0, false,   0.0,   0.0, true,155000.0,170000.0},
            {0x42, "Battery / ECU Voltage",  "V",    2, true,  9.0,    16.0, true,   12.2,  11.6, true,    14.9,    15.4},
            {0x04, "Calculated Engine Load", "%",    1, true,  0.0,   100.0, false,   0.0,   0.0, true,    90.0,    98.0},
            {0x0F, "Intake Air Temp",        "C",    1, true, -10.0,   95.0, false,   0.0,   0.0, true,    65.0,    80.0},
            {0x0D, "Vehicle Speed",          "km/h", 0, true,  0.0,   200.0, false,   0.0,   0.0, true,   130.0,   155.0},
            {0x49, "Accelerator Pedal D",    "%",    1, false, 0.0,   100.0, false,   0.0,   0.0, false,   90.0,    98.0},
            {0x2C, "Commanded EGR",          "%",    1, false, 0.0,   100.0, false,   0.0,   0.0, false,   90.0,    98.0},
            {0x10, "Mass Air Flow",          "g/s",  2, false, 0.0,   250.0, false,   0.0,   0.0, false,  210.0,   240.0},
            {0x5C, "Engine Oil Temp",        "C",    1, true,  0.0,   145.0, false,   0.0,   0.0, true,   118.0,   132.0}
        };
    } else {
        m_rules = {
            {0x05, "Coolant Temperature",    "C",    1, true,  0.0,   125.0, false,   0.0,   0.0, true,   103.0,   112.0},
            {0x0C, "Engine RPM",             "rpm",  0, true,  0.0,  7500.0, false,   0.0,   0.0, true,  5800.0,  6600.0},
            {0x0B, "Intake MAP",             "kPa",  0, true,  0.0,   255.0, false,   0.0,   0.0, true,   180.0,   220.0},
            {0x23, "Fuel Rail Pressure",     "kPa",  0, false, 0.0,180000.0, false,   0.0,   0.0, false,150000.0,170000.0},
            {0x42, "Battery / ECU Voltage",  "V",    2, true,  9.0,    16.0, true,   12.2,  11.6, true,    14.9,    15.4},
            {0x04, "Calculated Engine Load", "%",    1, true,  0.0,   100.0, false,   0.0,   0.0, true,    88.0,    96.0},
            {0x0F, "Intake Air Temp",        "C",    1, true, -20.0,   95.0, false,   0.0,   0.0, true,    60.0,    75.0},
            {0x0D, "Vehicle Speed",          "km/h", 0, true,  0.0,   220.0, false,   0.0,   0.0, true,   130.0,   160.0},
            {0x11, "Throttle Position",      "%",    1, false, 0.0,   100.0, false,   0.0,   0.0, false,   90.0,    98.0},
            {0x06, "Short Term Fuel Trim B1","%",    1, true, -25.0,    25.0, true,  -15.0, -20.0, true,    15.0,    20.0},
            {0x07, "Long Term Fuel Trim B1", "%",    1, true, -25.0,    25.0, true,  -12.0, -18.0, true,    12.0,    18.0},
            {0x5C, "Engine Oil Temp",        "C",    1, true,  0.0,   145.0, false,   0.0,   0.0, true,   118.0,   132.0}
        };
    }
}

bool MonitorConfig::loadFromFile(const std::string& path) {
    if (!std::filesystem::exists(path)) return false;
    try {
        jf::JJson root = jf::JJson::parseFile(path);
        if (!root.isObject() || !root["rules"].isArray()) return false;

        std::vector<MonitorRule> loaded;
        for (const auto& item : root["rules"].arr()) {
            if (!item.isObject()) continue;
            MonitorRule r;
            r.pid        = static_cast<uint8_t>(item["pid"].number<int>(0));
            r.name       = item["name"].str();
            r.unit       = item["unit"].str();
            r.decimals   = item["decimals"].number<int>(1);
            r.enabled    = item["enabled"].boolean(true);
            r.minRange   = item["minRange"].number(0.0);
            r.maxRange   = item["maxRange"].number(100.0);
            r.hasLow     = item["hasLow"].boolean(false);
            r.lowWarn    = item["lowWarn"].number(0.0);
            r.lowDanger  = item["lowDanger"].number(0.0);
            r.hasHigh    = item["hasHigh"].boolean(false);
            r.highWarn   = item["highWarn"].number(0.0);
            r.highDanger = item["highDanger"].number(0.0);
            if (r.pid != 0 && !r.name.empty()) {
                loaded.push_back(std::move(r));
            }
        }
        if (loaded.empty()) return false;
        m_rules = std::move(loaded);
        m_runtime.clear();
        JLOGC("elm.monitor", jf::JLogLevel::Info)
            << "Loaded " << m_rules.size() << " monitor rules from " << path;
        return true;
    } catch (const std::exception& e) {
        JLOGC("elm.monitor", jf::JLogLevel::Warn)
            << "Could not load monitor config " << path << ": " << e.what();
        return false;
    }
}

bool MonitorConfig::saveToFile(const std::string& path) const {
    try {
        std::filesystem::path p(path);
        if (p.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(p.parent_path(), ec);
        }

        jf::JJson::Array arr;
        for (const auto& r : m_rules) {
            jf::JJson obj = jf::JJson::object();
            obj["pid"]        = static_cast<int>(r.pid);
            obj["name"]       = r.name;
            obj["unit"]       = r.unit;
            obj["decimals"]   = r.decimals;
            obj["enabled"]    = r.enabled;
            obj["minRange"]   = r.minRange;
            obj["maxRange"]   = r.maxRange;
            obj["hasLow"]     = r.hasLow;
            obj["lowWarn"]    = r.lowWarn;
            obj["lowDanger"]  = r.lowDanger;
            obj["hasHigh"]    = r.hasHigh;
            obj["highWarn"]   = r.highWarn;
            obj["highDanger"] = r.highDanger;
            arr.push_back(std::move(obj));
        }

        jf::JJson root = jf::JJson::object();
        root["version"] = 1;
        root["rules"]   = jf::JJson(std::move(arr));
        root.dumpToFile(path, 2);
        return true;
    } catch (const std::exception& e) {
        JLOGC("elm.monitor", jf::JLogLevel::Error)
            << "Failed to save monitor config " << path << ": " << e.what();
        return false;
    }
}

const MonitorRule* MonitorConfig::findRule(uint8_t pid) const {
    for (const auto& r : m_rules) if (r.pid == pid) return &r;
    return nullptr;
}

MonitorRule* MonitorConfig::findRule(uint8_t pid) {
    for (auto& r : m_rules) if (r.pid == pid) return &r;
    return nullptr;
}

int MonitorConfig::addRuleForPid(uint8_t pid) {
    for (size_t i = 0; i < m_rules.size(); ++i) {
        if (m_rules[i].pid == pid) return static_cast<int>(i);
    }
    const PidDefinition* def = ObdDecoder::findPid(pid);
    if (!def) return -1;

    MonitorRule r;
    r.pid        = def->pid;
    r.name       = def->name;
    r.unit       = def->unit;
    r.decimals   = def->decimals;
    r.enabled    = true;
    r.minRange   = def->minVal;
    r.maxRange   = def->maxVal;
    r.hasLow     = false;
    r.lowWarn    = def->minVal;
    r.lowDanger  = def->minVal;
    r.hasHigh    = def->hasZones;
    r.highWarn   = def->hasZones ? def->warnVal : (def->minVal + (def->maxVal - def->minVal) * 0.85);
    r.highDanger = def->hasZones ? def->dangerVal : (def->minVal + (def->maxVal - def->minVal) * 0.95);
    m_rules.push_back(std::move(r));
    return static_cast<int>(m_rules.size()) - 1;
}

bool MonitorConfig::removeRule(size_t index) {
    if (index >= m_rules.size()) return false;
    uint8_t pid = m_rules[index].pid;
    m_rules.erase(m_rules.begin() + static_cast<ptrdiff_t>(index));
    m_runtime.erase(pid);
    return true;
}

AlertLevel MonitorConfig::evaluateOne(const MonitorRule& rule, double val, std::string& reasonOut) const {
    reasonOut.clear();
    if (!rule.enabled) return AlertLevel::Ok;

    if (rule.hasHigh && val >= rule.highDanger) {
        reasonOut = rule.name + " HIGH DANGER: " + fmtVal(val, rule.decimals) + " " + rule.unit +
                    " (>= " + fmtVal(rule.highDanger, rule.decimals) + ")";
        return AlertLevel::Danger;
    }
    if (rule.hasLow && val <= rule.lowDanger) {
        reasonOut = rule.name + " LOW DANGER: " + fmtVal(val, rule.decimals) + " " + rule.unit +
                    " (<= " + fmtVal(rule.lowDanger, rule.decimals) + ")";
        return AlertLevel::Danger;
    }
    if (rule.hasHigh && val >= rule.highWarn) {
        reasonOut = rule.name + " HIGH WARN: " + fmtVal(val, rule.decimals) + " " + rule.unit +
                    " (>= " + fmtVal(rule.highWarn, rule.decimals) + ")";
        return AlertLevel::Warning;
    }
    if (rule.hasLow && val <= rule.lowWarn) {
        reasonOut = rule.name + " LOW WARN: " + fmtVal(val, rule.decimals) + " " + rule.unit +
                    " (<= " + fmtVal(rule.lowWarn, rule.decimals) + ")";
        return AlertLevel::Warning;
    }
    return AlertLevel::Ok;
}

void MonitorConfig::applySampleToRule(const MonitorRule& rule,
                                      double val,
                                      std::vector<AlertEvent>& newEvents) {
    auto& rt = m_runtime[rule.pid];
    const AlertLevel prevLevel = rt.currentLevel;

    std::string reason;
    const AlertLevel level = evaluateOne(rule, val, reason);

    rt.hasValue      = true;
    rt.lastValue     = val;
    rt.currentLevel  = level;
    rt.currentReason = reason;

    if (level > rt.latchedLevel ||
        (level == rt.latchedLevel && level != AlertLevel::Ok &&
         ((rule.hasHigh && val > rt.latchedValue) || (rule.hasLow && val < rt.latchedValue)))) {
        rt.latchedLevel  = level;
        rt.latchedValue  = val;
        rt.latchedReason = reason;
    }

    // Emit an event on transition INTO a higher alert state (Ok -> Warn, Warn -> Danger, Ok -> Danger)
    if (level > prevLevel) {
        newEvents.push_back({nowClockStr(), rule.pid, level, reason});
    }
}

void MonitorConfig::evaluate(const std::vector<LiveSample>& samples,
                             std::vector<AlertEvent>& newEvents) {
    for (const auto& s : samples) {
        if (!s.valid) continue;
        if (const MonitorRule* rule = findRule(s.pid)) {
            applySampleToRule(*rule, s.value, newEvents);
        }
    }
}

void MonitorConfig::evaluateBatteryVoltage(double volts, std::vector<AlertEvent>& newEvents) {
    if (volts <= 0.1) return;
    if (const MonitorRule* rule = findRule(0x42)) {
        applySampleToRule(*rule, volts, newEvents);
    }
}

const MonitorRuntimeState* MonitorConfig::runtimeState(uint8_t pid) const {
    auto it = m_runtime.find(pid);
    return (it != m_runtime.end()) ? &it->second : nullptr;
}

void MonitorConfig::acknowledgeLatched() {
    for (auto& [pid, rt] : m_runtime) {
        rt.latchedLevel  = rt.currentLevel;
        rt.latchedValue  = rt.lastValue;
        rt.latchedReason = rt.currentReason;
    }
}

void MonitorConfig::resetRuntime() {
    m_runtime.clear();
}

AlertLevel MonitorConfig::highestActiveLevel(std::string* summaryOut) const {
    AlertLevel worst = AlertLevel::Ok;
    std::string msg;
    for (const auto& r : m_rules) {
        if (!r.enabled) continue;
        auto it = m_runtime.find(r.pid);
        if (it == m_runtime.end()) continue;
        if (it->second.currentLevel > worst) {
            worst = it->second.currentLevel;
            msg = it->second.currentReason;
        }
    }
    if (summaryOut) *summaryOut = msg;
    return worst;
}

AlertLevel MonitorConfig::highestLatchedLevel(std::string* summaryOut) const {
    AlertLevel worst = AlertLevel::Ok;
    std::string msg;
    for (const auto& r : m_rules) {
        if (!r.enabled) continue;
        auto it = m_runtime.find(r.pid);
        if (it == m_runtime.end()) continue;
        if (it->second.latchedLevel > worst) {
            worst = it->second.latchedLevel;
            msg = it->second.latchedReason;
        }
    }
    if (summaryOut) *summaryOut = msg;
    return worst;
}

} // namespace elm
