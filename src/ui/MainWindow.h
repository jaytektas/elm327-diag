#pragma once

#include "ChartWidget.h"
#include "GaugeWidget.h"
#include "StatusBannerWidget.h"
#include "../obd/AppConfig.h"
#include "../obd/ElmSession.h"
#include "../obd/MonitorConfig.h"
#include "../transport/BluetoothDiscovery.h"

#include <j/app/JAppWindow.h>
#include <j/core/GenesisComponents.h>
#include <j/core/JButton.h>
#include <j/core/JCheckBox.h>
#include <j/core/JComboBox.h>
#include <j/core/JContainer.h>
#include <j/core/JDataGrid.h>
#include <j/core/JDoubleSpinBox.h>
#include <j/core/JLabel.h>
#include <j/core/JLineEdit.h>
#include <j/core/JTabWidget.h>
#include <j/core/JTextArea.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace elm {

// Main JFramework application window for the ELM327 OBD-II Diagnostic Suite.
class MainWindow {
public:
    MainWindow(jf::JGuiApplication& app,
               jf::JAppWindow& win,
               std::function<void()> onCheckUpdates = {});
    ~MainWindow();

    void refreshDevices(bool runActiveBtScan);

private:
    enum class TargetKind : uint8_t {
        Simulator = 0,
        BluetoothClassic = 1,
        BluetoothBle = 2,
        SerialPort = 3
    };

    struct ConnectionTarget {
        TargetKind  kind{TargetKind::Simulator};
        std::string label;
        std::string addressOrPath;
        std::string bluezPath;
    };

    void buildToolbar();
    void buildDashboardTab();
    void buildMonitorsTab();
    void buildChartsTab();
    void buildDtcTab();
    void buildReadinessTab();
    void buildConsoleTab();
    void buildSettingsTab();
    void wireSessionCallbacks();

    void applyThemeAndScale();
    void applyAllConfigToUi();
    void applyMonitorRulesToGauges();
    void refreshMonitorsTable();
    void loadRuleIntoEditor(int ruleIdx);
    void saveEditorIntoRule();
    void loadConfigIntoSettingsUi();
    void saveSettingsFromUi();
    void appendAlertEvents(const std::vector<AlertEvent>& events);

    void populateTargetCombo(const std::vector<BluetoothDeviceInfo>& btDevices,
                             const std::vector<std::string>& serialNodes);
    void toggleConnection();
    void toggleCsvLogging();
    void handleClearDtcsClicked();
    void showQuickStartGuide();
    void refreshBanner();
    void configureChartSeries();
    void updateLiveDisplay(const std::vector<LiveSample>& samples, double pollHz);
    void updateVehicleDisplay(const VehicleInfo& info);
    void updateDtcDisplay(const std::vector<DtcCode>& dtcs, const FreezeFrame& ff);
    void updateReadinessDisplay(const ReadinessReport& report);
    void appendConsole(const std::string& line);
    void sendConsoleInput();

    jf::JGuiApplication&  m_app;
    jf::JAppWindow&       m_win;
    jf::JSceneGraph&      m_graph;
    std::function<void()> m_onCheckUpdates;

    AppConfig   m_config;
    std::string m_configPath;
    bool        m_startupAutoConnectDone{false};

    ElmSession                    m_session;
    std::vector<ConnectionTarget> m_targets;
    std::atomic<bool>             m_scanning{false};
    std::thread                   m_scanThread;

    // Toolbar hosted widgets
    std::unique_ptr<jf::JComboBox> m_targetCombo;
    std::unique_ptr<jf::JButton>   m_scanBtn;
    std::unique_ptr<jf::JButton>   m_connectBtn;
    std::unique_ptr<jf::JButton>   m_csvBtn;

    // Root container holding persistent guidance banner + main tabs
    std::unique_ptr<jf::JContainer> m_rootContainer;
    StatusBannerWidget*             m_banner{nullptr};
    jf::JTabWidget*                 m_tabs{nullptr};

    // Tab 1: Live Dashboard (8 configurable gauges in 4x2 grid)
    std::unique_ptr<jf::JContainer> m_dashPage;
    std::array<GaugeWidget*, 8>     m_gauges{};
    jf::JDataGrid*                  m_sensorGrid{nullptr};

    // Tab 2: Monitors & Alerts (configurable warnings & ranges)
    MonitorConfig                   m_monitors;
    std::string                     m_monitorsPath;
    int                             m_selectedRuleIdx{0};
    std::unique_ptr<jf::JContainer> m_monitorPage;
    jf::JComboBox*                  m_presetCombo{nullptr};
    jf::JComboBox*                  m_addMonitorPidCombo{nullptr};
    jf::JDataGrid*                  m_monitorGrid{nullptr};
    jf::JLabel*                     m_ruleEditTitle{nullptr};
    jf::JCheckBox*                  m_ruleEnabledChk{nullptr};
    jf::JCheckBox*                  m_ruleHasLowChk{nullptr};
    jf::JCheckBox*                  m_ruleHasHighChk{nullptr};
    jf::JDoubleSpinBox*             m_ruleMinSpin{nullptr};
    jf::JDoubleSpinBox*             m_ruleMaxSpin{nullptr};
    jf::JDoubleSpinBox*             m_ruleLowWarnSpin{nullptr};
    jf::JDoubleSpinBox*             m_ruleLowDangerSpin{nullptr};
    jf::JDoubleSpinBox*             m_ruleHighWarnSpin{nullptr};
    jf::JDoubleSpinBox*             m_ruleHighDangerSpin{nullptr};
    jf::JTextArea*                  m_alertLog{nullptr};

    // Tab 3: Live Charts
    std::unique_ptr<jf::JContainer> m_chartPage;
    jf::JComboBox*                  m_primaryPidCombo{nullptr};
    jf::JComboBox*                  m_secondaryPidCombo{nullptr};
    jf::JComboBox*                  m_windowCombo{nullptr};
    jf::JButton*                    m_pauseChartBtn{nullptr};
    ChartWidget*                    m_chartWidget{nullptr};
    int                             m_primarySeries{-1};
    int                             m_secondarySeries{-1};
    bool                            m_chartPaused{false};

    // Tab 4: Fault Codes & Freeze Frame
    std::unique_ptr<jf::JContainer> m_dtcPage;
    jf::JLabel*                     m_dtcSummaryLabel{nullptr};
    jf::JDataGrid*                  m_dtcGrid{nullptr};
    jf::JLabel*                     m_dtcDetailLabel{nullptr};
    jf::JLabel*                     m_ffHeaderLabel{nullptr};
    jf::JDataGrid*                  m_ffGrid{nullptr};
    std::vector<DtcCode>            m_lastDtcs;

    // Tab 5: Emissions Readiness & ECU Info
    std::unique_ptr<jf::JContainer> m_readinessPage;
    jf::JDataGrid*                  m_vehicleInfoGrid{nullptr};
    jf::JLabel*                     m_milStatusLabel{nullptr};
    jf::JDataGrid*                  m_readinessGrid{nullptr};

    // Tab 6: Raw AT / OBD Console
    std::unique_ptr<jf::JContainer> m_consolePage;
    jf::JTextArea*                  m_consoleLog{nullptr};
    jf::JLineEdit*                  m_consoleInput{nullptr};

    // Tab 7: Settings (Units, Gauge Slots, Appearance, Connection & Logging)
    std::unique_ptr<jf::JContainer> m_settingsPage;
    jf::JComboBox*                  m_tempUnitCombo{nullptr};
    jf::JComboBox*                  m_speedUnitCombo{nullptr};
    jf::JComboBox*                  m_pressUnitCombo{nullptr};
    jf::JComboBox*                  m_railUnitCombo{nullptr};
    jf::JComboBox*                  m_themeCombo{nullptr};
    jf::JComboBox*                  m_scaleCombo{nullptr};
    std::array<jf::JComboBox*, 8>   m_gaugeSlotCombos{};
    jf::JCheckBox*                  m_autoConnectChk{nullptr};
    jf::JCheckBox*                  m_autoCsvConnectChk{nullptr};
    jf::JCheckBox*                  m_autoCsvAlertChk{nullptr};
    jf::JCheckBox*                  m_alertBeepChk{nullptr};
    jf::JCheckBox*                  m_checkUpdatesChk{nullptr};
    jf::JCheckBox*                  m_betaUpdatesChk{nullptr};
    jf::JComboBox*                  m_rfcommChCombo{nullptr};
    jf::JComboBox*                  m_serialBaudCombo{nullptr};
    jf::JLineEdit*                  m_csvDirEdit{nullptr};

    // Live status bar & guidance state
    VehicleInfo             m_lastInfo;
    std::vector<LiveSample> m_lastSamples;
    double                  m_lastPollHz{0.0};
    double                  m_lastRpm{0.0};
    bool                    m_hasRpm{false};
    bool                    m_justClearedDtcs{false};
    bool                    m_milOn{false};
    int                     m_lastDtcCount{0};
    std::string             m_lastError;
    std::string             m_statusSummary{"Disconnected"};
};

} // namespace elm
