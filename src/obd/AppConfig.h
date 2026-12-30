#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace elm {

enum class TempUnit : uint8_t { Celsius = 0, Fahrenheit = 1 };
enum class SpeedUnit : uint8_t { Kmh = 0, Mph = 1 };
enum class PressureUnit : uint8_t { Kpa = 0, Bar = 1, Psi = 2 };
enum class RailPressureUnit : uint8_t { Kpa = 0, Mpa = 1, Bar = 2, Psi = 3 };
enum class ThemePreset : uint8_t { Dark = 0, SunlightHighContrast = 1, NightRed = 2 };

// Persistent application configuration (~/.config/elm327-diag/config.json).
// Covers units, 8 customizable dashboard gauge slots, auto-connect, CSV logging,
// alert actions, chart defaults, UI theme/scale, and update preferences.
struct AppConfig {
    // Display units
    TempUnit         tempUnit{TempUnit::Celsius};
    SpeedUnit        speedUnit{SpeedUnit::Kmh};
    PressureUnit     pressureUnit{PressureUnit::Kpa};
    RailPressureUnit railPressureUnit{RailPressureUnit::Kpa};

    // 8 customizable Live Dashboard gauge PIDs (4x2 grid)
    std::array<uint8_t, 8> gaugePids{0x0C, 0x0D, 0x05, 0x04, 0x49, 0x0B, 0x23, 0x42};

    // Connection & Logging
    bool        autoConnectOnStartup{false};
    int         lastTargetKind{0}; // 0=Sim, 1=BT Classic, 2=BLE, 3=Serial
    std::string lastTargetAddress;
    int         rfcommChannel{1};
    int         serialBaud{38400};
    bool        autoRecordCsvOnConnect{false};
    bool        autoRecordCsvOnAlert{true};
    std::string csvLogDirectory;

    // Alert behavior
    bool        audibleAlertBeep{true};

    // Chart & UI state persistence
    uint8_t     chartPrimaryPid{0x0C};
    uint8_t     chartSecondaryPid{0x05};
    int         chartWindowIdx{1}; // 0=30s, 1=60s, 2=180s, 3=300s
    int         activeTab{0};

    // Appearance & Updates
    ThemePreset theme{ThemePreset::Dark};
    int         uiScalePercent{100};
    bool        checkUpdatesOnStartup{true};
    bool        includeBetaUpdates{false};

    AppConfig();

    void resetDefaults();
    bool loadFromFile(const std::string& path);
    bool saveToFile(const std::string& path) const;

    // Unit conversion between canonical metric SI (ObdDecoder / MonitorRule) and active display units.
    double      toDisplayValue(uint8_t pid, double siValue) const;
    double      fromDisplayValue(uint8_t pid, double displayValue) const;
    std::string displayUnit(uint8_t pid) const;
    int         displayDecimals(uint8_t pid) const;
    std::vector<uint8_t> priorityPids() const;
};

} // namespace elm
