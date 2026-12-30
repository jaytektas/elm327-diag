#include "AppConfig.h"
#include "ObdDecoder.h"

#include <j/config/Json.h>
#include <j/core/Log.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace elm {

namespace {

std::string defaultCsvDir() {
    if (const char* home = std::getenv("HOME"); home && *home) {
        return std::string(home) + "/ELM327-logs";
    }
    return "./logs";
}

bool isTempPid(uint8_t pid) {
    return pid == 0x05 || pid == 0x0F || pid == 0x46 || pid == 0x5C;
}

bool isSpeedPid(uint8_t pid) {
    return pid == 0x0D;
}

bool isManifoldPressurePid(uint8_t pid) {
    return pid == 0x0B || pid == 0x33;
}

bool isRailPressurePid(uint8_t pid) {
    return pid == 0x23;
}

} // namespace

AppConfig::AppConfig() {
    resetDefaults();
}

void AppConfig::resetDefaults() {
    tempUnit               = TempUnit::Celsius;
    speedUnit              = SpeedUnit::Kmh;
    pressureUnit           = PressureUnit::Kpa;
    railPressureUnit       = RailPressureUnit::Kpa;
    gaugePids              = {0x0C, 0x0D, 0x05, 0x04, 0x49, 0x0B, 0x23, 0x42};
    autoConnectOnStartup   = false;
    lastTargetKind         = 0;
    lastTargetAddress.clear();
    rfcommChannel          = 1;
    serialBaud             = 38400;
    autoRecordCsvOnConnect = false;
    autoRecordCsvOnAlert   = true;
    csvLogDirectory        = defaultCsvDir();
    audibleAlertBeep       = true;
    chartPrimaryPid        = 0x0C;
    chartSecondaryPid      = 0x05;
    chartWindowIdx         = 1;
    activeTab              = 0;
    theme                  = ThemePreset::Dark;
    uiScalePercent         = 100;
    checkUpdatesOnStartup  = true;
    includeBetaUpdates     = false;
}

bool AppConfig::loadFromFile(const std::string& path) {
    if (!std::filesystem::exists(path)) return false;
    try {
        jf::JJson root = jf::JJson::parseFile(path);
        if (!root.isObject()) return false;

        tempUnit         = static_cast<TempUnit>(std::clamp(root["tempUnit"].number<int>(0), 0, 1));
        speedUnit        = static_cast<SpeedUnit>(std::clamp(root["speedUnit"].number<int>(0), 0, 1));
        pressureUnit     = static_cast<PressureUnit>(std::clamp(root["pressureUnit"].number<int>(0), 0, 2));
        railPressureUnit = static_cast<RailPressureUnit>(std::clamp(root["railPressureUnit"].number<int>(0), 0, 3));

        if (root["gaugePids"].isArray()) {
            const auto& arr = root["gaugePids"].arr();
            for (size_t i = 0; i < gaugePids.size() && i < arr.size(); ++i) {
                uint8_t p = static_cast<uint8_t>(arr[i].number<int>(gaugePids[i]));
                if (ObdDecoder::findPid(p)) gaugePids[i] = p;
            }
        }

        autoConnectOnStartup   = root["autoConnectOnStartup"].boolean(autoConnectOnStartup);
        lastTargetKind         = root["lastTargetKind"].number<int>(lastTargetKind);
        lastTargetAddress      = root["lastTargetAddress"].str();
        rfcommChannel          = std::clamp(root["rfcommChannel"].number<int>(rfcommChannel), 1, 8);
        serialBaud             = root["serialBaud"].number<int>(serialBaud);
        autoRecordCsvOnConnect = root["autoRecordCsvOnConnect"].boolean(autoRecordCsvOnConnect);
        autoRecordCsvOnAlert   = root["autoRecordCsvOnAlert"].boolean(autoRecordCsvOnAlert);
        if (std::string dir = root["csvLogDirectory"].str(); !dir.empty()) {
            csvLogDirectory = dir;
        }
        audibleAlertBeep       = root["audibleAlertBeep"].boolean(audibleAlertBeep);
        chartPrimaryPid        = static_cast<uint8_t>(root["chartPrimaryPid"].number<int>(chartPrimaryPid));
        chartSecondaryPid      = static_cast<uint8_t>(root["chartSecondaryPid"].number<int>(chartSecondaryPid));
        chartWindowIdx         = std::clamp(root["chartWindowIdx"].number<int>(chartWindowIdx), 0, 3);
        activeTab              = std::clamp(root["activeTab"].number<int>(activeTab), 0, 6);
        theme                  = static_cast<ThemePreset>(std::clamp(root["theme"].number<int>(0), 0, 2));
        uiScalePercent         = std::clamp(root["uiScalePercent"].number<int>(100), 80, 160);
        checkUpdatesOnStartup  = root["checkUpdatesOnStartup"].boolean(checkUpdatesOnStartup);
        includeBetaUpdates     = root["includeBetaUpdates"].boolean(includeBetaUpdates);

        JLOGC("elm.config", jf::JLogLevel::Info) << "Loaded app config from " << path;
        return true;
    } catch (const std::exception& e) {
        JLOGC("elm.config", jf::JLogLevel::Warn) << "Failed to load config " << path << ": " << e.what();
        return false;
    }
}

bool AppConfig::saveToFile(const std::string& path) const {
    try {
        std::filesystem::path p(path);
        if (p.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(p.parent_path(), ec);
        }

        jf::JJson::Array gArr;
        for (uint8_t pid : gaugePids) gArr.emplace_back(static_cast<int>(pid));

        jf::JJson root = jf::JJson::object();
        root["version"]                = 1;
        root["tempUnit"]               = static_cast<int>(tempUnit);
        root["speedUnit"]              = static_cast<int>(speedUnit);
        root["pressureUnit"]           = static_cast<int>(pressureUnit);
        root["railPressureUnit"]       = static_cast<int>(railPressureUnit);
        root["gaugePids"]              = jf::JJson(std::move(gArr));
        root["autoConnectOnStartup"]   = autoConnectOnStartup;
        root["lastTargetKind"]         = lastTargetKind;
        root["lastTargetAddress"]      = lastTargetAddress;
        root["rfcommChannel"]          = rfcommChannel;
        root["serialBaud"]             = serialBaud;
        root["autoRecordCsvOnConnect"] = autoRecordCsvOnConnect;
        root["autoRecordCsvOnAlert"]   = autoRecordCsvOnAlert;
        root["csvLogDirectory"]        = csvLogDirectory;
        root["audibleAlertBeep"]       = audibleAlertBeep;
        root["chartPrimaryPid"]        = static_cast<int>(chartPrimaryPid);
        root["chartSecondaryPid"]      = static_cast<int>(chartSecondaryPid);
        root["chartWindowIdx"]         = chartWindowIdx;
        root["activeTab"]              = activeTab;
        root["theme"]                  = static_cast<int>(theme);
        root["uiScalePercent"]         = uiScalePercent;
        root["checkUpdatesOnStartup"]  = checkUpdatesOnStartup;
        root["includeBetaUpdates"]     = includeBetaUpdates;

        root.dumpToFile(path, 2);
        return true;
    } catch (const std::exception& e) {
        JLOGC("elm.config", jf::JLogLevel::Error) << "Failed to save config " << path << ": " << e.what();
        return false;
    }
}

double AppConfig::toDisplayValue(uint8_t pid, double si) const {
    if (isTempPid(pid) && tempUnit == TempUnit::Fahrenheit) {
        return si * 9.0 / 5.0 + 32.0;
    }
    if (isSpeedPid(pid) && speedUnit == SpeedUnit::Mph) {
        return si * 0.621371;
    }
    if (isManifoldPressurePid(pid)) {
        if (pressureUnit == PressureUnit::Bar) return si / 100.0;
        if (pressureUnit == PressureUnit::Psi) return si * 0.145038;
    }
    if (isRailPressurePid(pid)) {
        if (railPressureUnit == RailPressureUnit::Mpa) return si / 1000.0;
        if (railPressureUnit == RailPressureUnit::Bar) return si / 100.0;
        if (railPressureUnit == RailPressureUnit::Psi) return si * 0.145038;
    }
    return si;
}

double AppConfig::fromDisplayValue(uint8_t pid, double disp) const {
    if (isTempPid(pid) && tempUnit == TempUnit::Fahrenheit) {
        return (disp - 32.0) * 5.0 / 9.0;
    }
    if (isSpeedPid(pid) && speedUnit == SpeedUnit::Mph) {
        return disp / 0.621371;
    }
    if (isManifoldPressurePid(pid)) {
        if (pressureUnit == PressureUnit::Bar) return disp * 100.0;
        if (pressureUnit == PressureUnit::Psi) return disp / 0.145038;
    }
    if (isRailPressurePid(pid)) {
        if (railPressureUnit == RailPressureUnit::Mpa) return disp * 1000.0;
        if (railPressureUnit == RailPressureUnit::Bar) return disp * 100.0;
        if (railPressureUnit == RailPressureUnit::Psi) return disp / 0.145038;
    }
    return disp;
}

std::string AppConfig::displayUnit(uint8_t pid) const {
    if (isTempPid(pid)) return (tempUnit == TempUnit::Fahrenheit) ? "F" : "C";
    if (isSpeedPid(pid)) return (speedUnit == SpeedUnit::Mph) ? "mph" : "km/h";
    if (isManifoldPressurePid(pid)) {
        if (pressureUnit == PressureUnit::Bar) return "bar";
        if (pressureUnit == PressureUnit::Psi) return "psi";
        return "kPa";
    }
    if (isRailPressurePid(pid)) {
        if (railPressureUnit == RailPressureUnit::Mpa) return "MPa";
        if (railPressureUnit == RailPressureUnit::Bar) return "bar";
        if (railPressureUnit == RailPressureUnit::Psi) return "psi";
        return "kPa";
    }
    if (const PidDefinition* def = ObdDecoder::findPid(pid)) return def->unit;
    return "";
}

int AppConfig::displayDecimals(uint8_t pid) const {
    if (isManifoldPressurePid(pid)) {
        if (pressureUnit == PressureUnit::Bar) return 2;
        if (pressureUnit == PressureUnit::Psi) return 1;
        return 0;
    }
    if (isRailPressurePid(pid)) {
        if (railPressureUnit == RailPressureUnit::Mpa) return 1;
        return 0;
    }
    if (const PidDefinition* def = ObdDecoder::findPid(pid)) return def->decimals;
    return 1;
}

std::vector<uint8_t> AppConfig::priorityPids() const {
    std::vector<uint8_t> out;
    auto pushUnique = [&](uint8_t p) {
        if (p != 0 && std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    };
    for (uint8_t p : gaugePids) pushUnique(p);
    // Always keep RPM (0x0C) in priority list so Clear-DTC engine-running check is instant
    pushUnique(0x0C);
    pushUnique(chartPrimaryPid);
    pushUnique(chartSecondaryPid);
    return out;
}

} // namespace elm
