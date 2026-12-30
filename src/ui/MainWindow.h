#pragma once

#include "ChartWidget.h"
#include "GaugeWidget.h"
#include "StatusBannerWidget.h"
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

#include <atomic>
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
        Simulator,
        BluetoothClassic,
        BluetoothBle,
        SerialPort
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
    void wireSessionCallbacks();

    void applyMonitorRulesToGauges();
    void refreshMonitorsTable();
    void loadRuleIntoEditor(int ruleIdx);
    void saveEditorIntoRule();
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

    ElmSession m_session;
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
    GaugeWidget* m_rpmGauge{nullptr};
    GaugeWidget* m_speedGauge{nullptr};
    GaugeWidget* m_coolantGauge{nullptr};
    GaugeWidget* m_loadGauge{nullptr};
    GaugeWidget* m_throttleGauge{nullptr};
    GaugeWidget* m_mapGauge{nullptr};
    GaugeWidget* m_railGauge{nullptr};
    GaugeWidget* m_voltGauge{nullptr};
    jf::JDataGrid* m_sensorGrid{nullptr};

    // Tab 2: Monitors & Alerts (configurable warnings & ranges)
    MonitorConfig m_monitors;
    std::string   m_monitorsPath;
    int           m_selectedRuleIdx{0};
    std::unique_ptr<jf::JContainer> m_monitorPage;
    jf::JComboBox*      m_presetCombo{nullptr};
    jf::JDataGrid*      m_monitorGrid{nullptr};
    jf::JLabel*         m_ruleEditTitle{nullptr};
    jf::JCheckBox*      m_ruleEnabledChk{nullptr};
    jf::JCheckBox*      m_ruleHasLowChk{nullptr};
    jf::JCheckBox*      m_ruleHasHighChk{nullptr};
    jf::JDoubleSpinBox* m_ruleMinSpin{nullptr};
    jf::JDoubleSpinBox* m_ruleMaxSpin{nullptr};
    jf::JDoubleSpinBox* m_ruleLowWarnSpin{nullptr};
    jf::JDoubleSpinBox* m_ruleLowDangerSpin{nullptr};
    jf::JDoubleSpinBox* m_ruleHighWarnSpin{nullptr};
    jf::JDoubleSpinBox* m_ruleHighDangerSpin{nullptr};
    jf::JTextArea*      m_alertLog{nullptr};

    // Tab 2: Live Charts
    std::unique_ptr<jf::JContainer> m_chartPage;
    jf::JComboBox* m_primaryPidCombo{nullptr};
    jf::JComboBox* m_secondaryPidCombo{nullptr};
    jf::JComboBox* m_windowCombo{nullptr};
    jf::JButton*   m_pauseChartBtn{nullptr};
    ChartWidget*   m_chartWidget{nullptr};
    uint8_t        m_primaryPid{0x0C};   // RPM
    uint8_t        m_secondaryPid{0x05}; // Coolant
    int            m_primarySeries{-1};
    int            m_secondarySeries{-1};
    bool           m_chartPaused{false};

    // Tab 3: Fault Codes & Freeze Frame
    std::unique_ptr<jf::JContainer> m_dtcPage;
    jf::JLabel*    m_dtcSummaryLabel{nullptr};
    jf::JDataGrid* m_dtcGrid{nullptr};
    jf::JLabel*    m_dtcDetailLabel{nullptr};
    jf::JLabel*    m_ffHeaderLabel{nullptr};
    jf::JDataGrid* m_ffGrid{nullptr};
    std::vector<DtcCode> m_lastDtcs;

    // Tab 4: Emissions Readiness & ECU Info
    std::unique_ptr<jf::JContainer> m_readinessPage;
    jf::JDataGrid* m_vehicleInfoGrid{nullptr};
    jf::JLabel*    m_milStatusLabel{nullptr};
    jf::JDataGrid* m_readinessGrid{nullptr};

    // Tab 5: Raw AT / OBD Console
    std::unique_ptr<jf::JContainer> m_consolePage;
    jf::JTextArea* m_consoleLog{nullptr};
    jf::JLineEdit* m_consoleInput{nullptr};

    // Live status bar & guidance state
    VehicleInfo m_lastInfo;
    double      m_lastPollHz{0.0};
    double      m_lastRpm{0.0};
    bool        m_hasRpm{false};
    bool        m_justClearedDtcs{false};
    bool        m_milOn{false};
    int         m_lastDtcCount{0};
    std::string m_lastError;
    std::string m_statusSummary{"Disconnected"};
};

} // namespace elm
