#include "MainWindow.h"

#include "../obd/ObdDecoder.h"
#include "../transport/BleTransport.h"
#include "../transport/RfcommTransport.h"
#include "../transport/SerialTransport.h"
#include "../transport/SimulatorTransport.h"

#include <j/config/Settings.h>
#include <j/core/Dialog.h>
#include <j/core/JStyle.h>
#include <j/core/Log.h>
#include <j/core/MainThreadDispatcher.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace elm {

namespace {

std::string fmtNum(double v, int decimals) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

std::string configDirPath() {
    if (const char* home = std::getenv("HOME"); home && *home) {
        return std::string(home) + "/.config/elm327-diag";
    }
    return ".";
}

jf::JColor colorFromStyle(const uint8_t rgba[4]) {
    return jf::rgba(rgba[0], rgba[1], rgba[2], rgba[3]);
}

int pidCatalogIndex(uint8_t pid) {
    const auto& cat = ObdDecoder::pidCatalog();
    for (size_t i = 0; i < cat.size(); ++i) {
        if (cat[i].pid == pid) return static_cast<int>(i);
    }
    return 0;
}

jf::JSerialPort::JBaudRate toSerialBaud(int baud) {
    switch (baud) {
        case 9600:   return jf::JSerialPort::JBaudRate::B9600_;
        case 19200:  return jf::JSerialPort::JBaudRate::B19200_;
        case 57600:  return jf::JSerialPort::JBaudRate::B57600_;
        case 115200: return jf::JSerialPort::JBaudRate::B115200_;
        default:     return jf::JSerialPort::JBaudRate::B38400_;
    }
}

void setRgba(uint8_t dst[4], uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = a;
}

jf::JStyle buildThemeStyle(ThemePreset preset) {
    jf::JStyle s; // Default Dark JFramework theme
    if (preset == ThemePreset::SunlightHighContrast) {
        // High-contrast light/daylight scheme for bright cab / outdoor viewing
        setRgba(s.Surface0,        240, 242, 246);
        setRgba(s.Surface1,        252, 253, 255);
        setRgba(s.Surface2,        226, 230, 238);
        setRgba(s.Surface3,        205, 212, 224);
        setRgba(s.Border,          120, 128, 142);
        setRgba(s.TextPrimary,      14,  18,  24);
        setRgba(s.TextSecondary,    62,  70,  84);
        setRgba(s.ControlText,      16,  20,  28);
        setRgba(s.FieldText,        16,  20,  28);
        setRgba(s.LabelText,        28,  34,  44);
        setRgba(s.MutedText,        95, 104, 118);
        setRgba(s.FieldPlaceholder,120, 128, 140);
        setRgba(s.InputFieldBg,    255, 255, 255);
        setRgba(s.PopupBg,         248, 250, 252);
        setRgba(s.PopupInnerBg,    252, 253, 255, 252);
        setRgba(s.PopupItemText,    18,  22,  30);
        setRgba(s.TitleBar,        224, 228, 236);
        setRgba(s.TitleBarText,     18,  22,  30);
        setRgba(s.DialogBg,        244, 246, 250);
        setRgba(s.DialogTitleBg,   224, 228, 236);
        setRgba(s.ChartBg,         252, 253, 255);
        setRgba(s.ChartTitleText,   18,  22,  30);
        setRgba(s.ChartAxisText,    60,  68,  82);
        setRgba(s.Accent,            0,  96, 214);
        setRgba(s.Success,          18, 138,  52);
        setRgba(s.Warning,         196, 106,   0);
        setRgba(s.Danger,          206,  32,  24);
    } else if (preset == ThemePreset::NightRed) {
        // Low-glare night driving cockpit palette
        setRgba(s.Surface0,         10,   6,   6);
        setRgba(s.Surface1,         20,  11,  11);
        setRgba(s.Surface2,         34,  18,  18);
        setRgba(s.Surface3,         48,  24,  24);
        setRgba(s.Border,           88,  42,  42);
        setRgba(s.TextPrimary,     245, 196, 192);
        setRgba(s.TextSecondary,   184, 128, 124);
        setRgba(s.ControlText,     240, 188, 184);
        setRgba(s.FieldText,       240, 188, 184);
        setRgba(s.LabelText,       225, 168, 164);
        setRgba(s.MutedText,       148,  98,  96);
        setRgba(s.InputFieldBg,     14,   8,   8);
        setRgba(s.TitleBar,         16,   9,   9);
        setRgba(s.TitleBarText,    235, 175, 170);
        setRgba(s.ChartBg,          14,   8,   8);
        setRgba(s.ChartTitleText,  240, 188, 184);
        setRgba(s.ChartAxisText,   178, 122, 118);
        setRgba(s.Accent,          224,  68,  48);
        setRgba(s.PrimaryBtnBg,    185,  46,  34);
        setRgba(s.Success,          96, 190,  96);
        setRgba(s.Warning,         245, 155,  24);
        setRgba(s.Danger,          255,  54,  48);
    }
    return s;
}

} // namespace

MainWindow::MainWindow(jf::JGuiApplication& app,
                       jf::JAppWindow& win,
                       std::function<void()> onCheckUpdates)
    : m_app(app), m_win(win), m_graph(app.sceneGraph()), m_onCheckUpdates(std::move(onCheckUpdates))
{
    m_configPath   = configDirPath() + "/config.json";
    m_monitorsPath = configDirPath() + "/monitors.json";

    m_config.loadFromFile(m_configPath);
    if (!m_monitors.loadFromFile(m_monitorsPath)) {
        m_monitors.applyPreset(MonitorPreset::DieselBreakIn);
    }

    applyThemeAndScale();
    buildToolbar();

    const float pad = jf::JStyle::current().fieldPadding;
    m_rootContainer = std::make_unique<jf::JContainer>(m_graph, 1200.0f, 700.0f);
    m_rootContainer->setLayoutMode(jf::JLayoutMode::Flex)
                   ->setDirection(jf::JFlexDirection::Column)
                   ->setGap(pad * 0.5f)
                   ->setPadding(jf::JEdges(pad, pad * 0.5f, pad, 0.f))
                   ->setAlignItems(jf::JAlignItems::Stretch)
                   ->setShrinkStretchyFirst(true);

    m_banner = m_rootContainer->add(std::make_unique<StatusBannerWidget>(m_graph));

    auto tabs = std::make_unique<jf::JTabWidget>(m_graph, 1200.0f, 640.0f);
    tabs->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    tabs->setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    m_tabs = m_rootContainer->add(std::move(tabs));

    buildDashboardTab();
    buildMonitorsTab();
    buildChartsTab();
    buildDtcTab();
    buildReadinessTab();
    buildConsoleTab();
    buildSettingsTab();

    m_tabs->addTab("Live Dashboard", m_dashPage.get());
    m_tabs->addTab("Monitors & Alerts", m_monitorPage.get());
    m_tabs->addTab("Telemetry Charts", m_chartPage.get());
    m_tabs->addTab("Fault Codes (DTCs)", m_dtcPage.get());
    m_tabs->addTab("Readiness & ECU", m_readinessPage.get());
    m_tabs->addTab("Raw AT/OBD Console", m_consolePage.get());
    m_tabs->addTab("Settings", m_settingsPage.get());

    m_tabs->onTabChanged.connect([this](int idx) {
        if (idx >= 0 && idx <= 6 && m_config.activeTab != idx) {
            m_config.activeTab = idx;
            m_config.saveToFile(m_configPath);
        }
    });
    if (m_config.activeTab >= 0 && m_config.activeTab < m_tabs->tabCount()) {
        m_tabs->setActiveTab(m_config.activeTab);
    }

    m_win.setCentralWidget(m_rootContainer.get());

    applyAllConfigToUi();
    loadRuleIntoEditor(0);
    loadConfigIntoSettingsUi();

    m_win.setStatusText("Ready — plug in your ELM327, turn ignition ON, pick adapter above and click Connect.");
    m_win.setLiveStatus([this]() -> std::string {
        std::string s = m_statusSummary;
        if (m_lastInfo.hasBatteryVolts) {
            s += "  |  Batt: " + fmtNum(m_lastInfo.batteryVolts, 1) + " V";
        }
        if (m_session.isConnected() && m_lastInfo.ecuResponding && m_lastPollHz > 0.1) {
            s += "  |  " + fmtNum(m_lastPollHz, 1) + " PID/s";
        }
        if (m_session.isCsvLogging()) {
            s += "  |  REC CSV (" + std::to_string(m_session.csvRowCount()) + " rows)";
        }
        return s;
    }, 300);

    refreshBanner();
    wireSessionCallbacks();
    refreshDevices(false);
}

MainWindow::~MainWindow() {
    m_config.saveToFile(m_configPath);
    m_monitors.saveToFile(m_monitorsPath);
    m_session.disconnect();
    if (m_scanThread.joinable()) {
        m_scanThread.join();
    }
}

void MainWindow::applyThemeAndScale() {
    jf::JStyle::apply(buildThemeStyle(m_config.theme));
    const float scale = std::clamp(m_config.uiScalePercent, 80, 160) / 100.0f;
    m_win.setUiScale(scale);
}

void MainWindow::applyAllConfigToUi() {
    m_session.setPriorityPids(m_config.priorityPids());
    applyMonitorRulesToGauges();
    refreshMonitorsTable();
    loadRuleIntoEditor(m_selectedRuleIdx);
    configureChartSeries();
    if (!m_lastSamples.empty()) {
        updateLiveDisplay(m_lastSamples, m_lastPollHz);
    }
    jf::JSettings::instance().set("updates.checkOnStartup", m_config.checkUpdatesOnStartup);
    jf::JSettings::instance().set("updates.beta", m_config.includeBetaUpdates);
    jf::JSettings::instance().saveJson();
}

void MainWindow::buildToolbar() {
    auto& tb = m_win.toolBar();

    m_targetCombo = std::make_unique<jf::JComboBox>(m_graph, std::vector<std::string>{"Loading adapters..."}, 340.0f);
    m_targetCombo->setMode(jf::JComboBoxMode::Popup);

    m_scanBtn = std::make_unique<jf::JButton>(m_graph, "Scan BT", 96.0f);
    m_scanBtn->onClicked.connect([this] { refreshDevices(true); });

    m_connectBtn = std::make_unique<jf::JButton>(m_graph, "Connect", 104.0f);
    m_connectBtn->onClicked.connect([this] { toggleConnection(); });

    m_csvBtn = std::make_unique<jf::JButton>(m_graph, "Record CSV", 112.0f);
    m_csvBtn->onClicked.connect([this] { toggleCsvLogging(); });

    tb.addWidget(m_targetCombo.get(), 340.0f);
    tb.addWidget(m_scanBtn.get(), 96.0f);
    tb.addWidget(m_connectBtn.get(), 104.0f);
    tb.addSeparator();
    tb.addButton("Read DTCs", [this] {
        if (m_session.isConnected()) {
            m_win.showStatus("Reading stored/pending/permanent DTCs and freeze frame...", 3000);
            m_session.requestDtcAndFreezeFrame();
            m_tabs->setActiveTab(3);
        } else {
            m_win.showStatus("Connect to an adapter first.", 2500);
        }
    });
    tb.addButton("Reset Min/Max", [this] {
        m_session.resetMinMax();
        m_win.showStatus("Reset live sensor Min/Max values.", 2000);
    });
    tb.addSeparator();
    tb.addWidget(m_csvBtn.get(), 112.0f);
    tb.addSeparator();
    tb.addButton("Guide", [this] { showQuickStartGuide(); });
    if (m_onCheckUpdates) {
        tb.addButton("Check Updates", [this] { m_onCheckUpdates(); });
    }
}

void MainWindow::buildDashboardTab() {
    const float pad = jf::JStyle::current().fieldPadding;

    m_dashPage = std::make_unique<jf::JContainer>(m_graph);
    m_dashPage->setLayoutMode(jf::JLayoutMode::Flex)
              ->setDirection(jf::JFlexDirection::Column)
              ->setGap(pad)
              ->setPadding(jf::JEdges(pad))
              ->setAlignItems(jf::JAlignItems::Stretch)
              ->setShrinkStretchyFirst(true);

    // Top: 8 configurable radial automotive gauges in a 4x2 grid
    auto gaugeGrid = std::make_unique<jf::JContainer>(m_graph);
    gaugeGrid->setLayoutMode(jf::JLayoutMode::Grid)
             ->setColumns(4)
             ->setGap(pad);
    m_graph.getLayout(gaugeGrid->getNodeId()).minHeight = 300.0f;
    gaugeGrid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    gaugeGrid->setVSizePolicy(jf::JSizePolicyMode::Preferred, 0);

    for (size_t i = 0; i < m_gauges.size(); ++i) {
        m_gauges[i] = gaugeGrid->add(
            std::make_unique<GaugeWidget>(m_graph, "Gauge " + std::to_string(i + 1), "", 0, 100, 1));
    }
    m_dashPage->add(std::move(gaugeGrid));

    // Bottom: live sensor readout grid (displayed in active units)
    auto grid = std::make_unique<jf::JDataGrid>(
        m_graph, std::vector<std::string>{"PID", "Sensor", "Value", "Min", "Max", "Unit"});
    grid->setColumnWidths({70.f, 280.f, 110.f, 100.f, 100.f, 80.f});
    grid->setColumnAlignments({
        jf::JDataGrid::ColAlign::Left,
        jf::JDataGrid::ColAlign::Left,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Left
    });
    grid->setColumnsResizable(true);
    grid->setSortable(true);
    grid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    grid->setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    m_sensorGrid = m_dashPage->add(std::move(grid));
}

void MainWindow::buildMonitorsTab() {
    const float pad = jf::JStyle::current().fieldPadding;

    m_monitorPage = std::make_unique<jf::JContainer>(m_graph);
    m_monitorPage->setLayoutMode(jf::JLayoutMode::Flex)
                 ->setDirection(jf::JFlexDirection::Column)
                 ->setGap(pad * 0.7f)
                 ->setPadding(jf::JEdges(pad))
                 ->setAlignItems(jf::JAlignItems::Stretch)
                 ->setShrinkStretchyFirst(true);

    // Top row: presets + add/remove sensor + alert controls
    auto topRow = std::make_unique<jf::JContainer>(m_graph);
    topRow->setLayoutMode(jf::JLayoutMode::Flex)
          ->setDirection(jf::JFlexDirection::JRow)
          ->setGap(pad * 0.75f)
          ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(topRow->getNodeId()).boundingBox.height = jf::JStyle::current().controlHeight + 6.0f;
    topRow->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    auto pCombo = std::make_unique<jf::JComboBox>(
        m_graph,
        std::vector<std::string>{
            MonitorConfig::presetName(MonitorPreset::DieselBreakIn),
            MonitorConfig::presetName(MonitorPreset::DieselNormal),
            MonitorConfig::presetName(MonitorPreset::PetrolStd)
        },
        215.0f);
    pCombo->setMode(jf::JComboBoxMode::Popup);
    pCombo->setCurrentIndex(0);
    m_presetCombo = topRow->add(std::move(pCombo));

    auto applyPresetBtn = std::make_unique<jf::JButton>(m_graph, "Apply Preset", 104.0f);
    applyPresetBtn->onClicked.connect([this] {
        int idx = std::clamp(m_presetCombo->currentIndex(), 0, 2);
        auto preset = static_cast<MonitorPreset>(idx);
        m_monitors.applyPreset(preset);
        m_monitors.saveToFile(m_monitorsPath);
        applyMonitorRulesToGauges();
        refreshMonitorsTable();
        loadRuleIntoEditor(0);
        refreshBanner();
        m_win.showStatus(std::string("Applied monitor preset: ") + MonitorConfig::presetName(preset), 3500);
    });
    topRow->add(std::move(applyPresetBtn));

    std::vector<std::string> catLabels;
    for (const auto& def : ObdDecoder::pidCatalog()) {
        catLabels.push_back(def.id + " - " + def.name);
    }
    auto addPidCombo = std::make_unique<jf::JComboBox>(m_graph, catLabels, 200.0f);
    addPidCombo->setMode(jf::JComboBoxMode::Popup);
    addPidCombo->setCurrentIndex(0);
    m_addMonitorPidCombo = topRow->add(std::move(addPidCombo));

    auto addMonBtn = std::make_unique<jf::JButton>(m_graph, "+ Add", 70.0f);
    addMonBtn->onClicked.connect([this] {
        int ci = m_addMonitorPidCombo->currentIndex();
        const auto& cat = ObdDecoder::pidCatalog();
        if (ci < 0 || ci >= static_cast<int>(cat.size())) return;
        int idx = m_monitors.addRuleForPid(cat[static_cast<size_t>(ci)].pid);
        if (idx >= 0) {
            m_monitors.saveToFile(m_monitorsPath);
            applyMonitorRulesToGauges();
            refreshMonitorsTable();
            loadRuleIntoEditor(idx);
            m_win.showStatus("Monitoring " + cat[static_cast<size_t>(ci)].name, 2500);
        }
    });
    topRow->add(std::move(addMonBtn));

    auto remMonBtn = std::make_unique<jf::JButton>(m_graph, "Remove", 78.0f);
    remMonBtn->onClicked.connect([this] {
        if (m_selectedRuleIdx >= 0 && m_selectedRuleIdx < static_cast<int>(m_monitors.rules().size())) {
            std::string name = m_monitors.rules()[static_cast<size_t>(m_selectedRuleIdx)].name;
            m_monitors.removeRule(static_cast<size_t>(m_selectedRuleIdx));
            m_monitors.saveToFile(m_monitorsPath);
            if (m_selectedRuleIdx >= static_cast<int>(m_monitors.rules().size())) {
                m_selectedRuleIdx = std::max(0, static_cast<int>(m_monitors.rules().size()) - 1);
            }
            applyMonitorRulesToGauges();
            refreshMonitorsTable();
            loadRuleIntoEditor(m_selectedRuleIdx);
            refreshBanner();
            m_win.showStatus("Removed monitor: " + name, 2500);
        }
    });
    topRow->add(std::move(remMonBtn));

    auto ackBtn = std::make_unique<jf::JButton>(m_graph, "Acknowledge Alerts", 142.0f);
    ackBtn->onClicked.connect([this] {
        m_monitors.acknowledgeLatched();
        refreshMonitorsTable();
        refreshBanner();
        m_win.showStatus("Latched monitor alerts acknowledged.", 2500);
    });
    topRow->add(std::move(ackBtn));

    auto clearLogBtn = std::make_unique<jf::JButton>(m_graph, "Clear Log", 86.0f);
    clearLogBtn->onClicked.connect([this] {
        if (m_alertLog) m_alertLog->setText("");
    });
    topRow->add(std::move(clearLogBtn));

    m_monitorPage->add(std::move(topRow));

    m_monitorPage->add(std::make_unique<jf::JLabel>(
        m_graph,
        "Click any sensor row to customize its gauge scale (Min..Max) and Low/High Warning & Danger alerts in your active display units. Changes persist automatically.",
        1040.0f));

    // Monitor table
    auto mGrid = std::make_unique<jf::JDataGrid>(
        m_graph,
        std::vector<std::string>{"Sensor", "Watch", "Live", "Status", "Scale (Min..Max)", "Low Warn / Danger", "High Warn / Danger", "Latched Peak"});
    mGrid->setColumnWidths({190.f, 65.f, 95.f, 80.f, 145.f, 145.f, 155.f, 145.f});
    mGrid->setColumnAlignments({
        jf::JDataGrid::ColAlign::Left,
        jf::JDataGrid::ColAlign::Center,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Center,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Left
    });
    mGrid->setColumnsResizable(true);
    mGrid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    mGrid->setVSizePolicy(jf::JSizePolicyMode::Expanding, 2);
    mGrid->onSelectionChanged.connect([this](int row) {
        if (row >= 0 && row < static_cast<int>(m_monitors.rules().size())) {
            loadRuleIntoEditor(row);
        }
    });
    m_monitorGrid = m_monitorPage->add(std::move(mGrid));

    // Rule Editor Row 1: selected sensor name + toggles
    auto editRow1 = std::make_unique<jf::JContainer>(m_graph);
    editRow1->setLayoutMode(jf::JLayoutMode::Flex)
            ->setDirection(jf::JFlexDirection::JRow)
            ->setGap(pad)
            ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(editRow1->getNodeId()).boundingBox.height = jf::JStyle::current().controlHeight + 4.0f;
    editRow1->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    m_ruleEditTitle  = editRow1->add(std::make_unique<jf::JLabel>(m_graph, "Editing: Coolant Temperature", 260.0f));
    m_ruleEnabledChk = editRow1->add(std::make_unique<jf::JCheckBox>(m_graph, "Monitor Active", 130.0f));
    m_ruleHasLowChk  = editRow1->add(std::make_unique<jf::JCheckBox>(m_graph, "Low Alerts", 110.0f));
    m_ruleHasHighChk = editRow1->add(std::make_unique<jf::JCheckBox>(m_graph, "High Alerts", 110.0f));

    auto saveRuleBtn = std::make_unique<jf::JButton>(m_graph, "Apply & Save Rule", 145.0f);
    saveRuleBtn->onClicked.connect([this] { saveEditorIntoRule(); });
    editRow1->add(std::move(saveRuleBtn));
    m_monitorPage->add(std::move(editRow1));

    // Rule Editor Row 2: numeric thresholds (in active display units!)
    auto editRow2 = std::make_unique<jf::JContainer>(m_graph);
    editRow2->setLayoutMode(jf::JLayoutMode::Flex)
            ->setDirection(jf::JFlexDirection::JRow)
            ->setGap(pad * 0.7f)
            ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(editRow2->getNodeId()).boundingBox.height = jf::JStyle::current().controlHeight + 6.0f;
    editRow2->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    auto addSpin = [&](const char* lbl, float lw) -> jf::JDoubleSpinBox* {
        editRow2->add(std::make_unique<jf::JLabel>(m_graph, lbl, lw));
        return editRow2->add(std::make_unique<jf::JDoubleSpinBox>(m_graph, -500.0, 250000.0, 1.0, 2, 96.0f));
    };

    m_ruleMinSpin        = addSpin("Min:", 34.0f);
    m_ruleMaxSpin        = addSpin("Max:", 36.0f);
    m_ruleLowWarnSpin    = addSpin("Low Warn:", 68.0f);
    m_ruleLowDangerSpin  = addSpin("Low Dng:", 62.0f);
    m_ruleHighWarnSpin   = addSpin("Hi Warn:", 60.0f);
    m_ruleHighDangerSpin = addSpin("Hi Dng:", 54.0f);
    m_monitorPage->add(std::move(editRow2));

    // Alert history log
    m_monitorPage->add(std::make_unique<jf::JLabel>(m_graph, "Alert Event Log (recorded whenever a monitored sensor crosses Warning or Danger):", 700.0f));
    auto alog = std::make_unique<jf::JTextArea>(m_graph, "No alerts triggered yet — all monitored sensors within safe range.", 800.0f, 100.0f);
    alog->setReadOnly(true);
    alog->setMouseSelection(true);
    alog->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    alog->setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    m_alertLog = m_monitorPage->add(std::move(alog));
}

void MainWindow::buildChartsTab() {
    const float pad = jf::JStyle::current().fieldPadding;

    m_chartPage = std::make_unique<jf::JContainer>(m_graph);
    m_chartPage->setLayoutMode(jf::JLayoutMode::Flex)
               ->setDirection(jf::JFlexDirection::Column)
               ->setGap(pad)
               ->setPadding(jf::JEdges(pad))
               ->setAlignItems(jf::JAlignItems::Stretch)
               ->setShrinkStretchyFirst(true);

    auto ctrlRow = std::make_unique<jf::JContainer>(m_graph);
    ctrlRow->setLayoutMode(jf::JLayoutMode::Flex)
           ->setDirection(jf::JFlexDirection::JRow)
           ->setGap(pad)
           ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(ctrlRow->getNodeId()).boundingBox.height = jf::JStyle::current().controlHeight + 6.0f;
    ctrlRow->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    std::vector<std::string> pidLabels;
    for (const auto& def : ObdDecoder::pidCatalog()) {
        pidLabels.push_back(def.id + " - " + def.name);
    }

    ctrlRow->add(std::make_unique<jf::JLabel>(m_graph, "Left Axis:", 72.0f));
    auto pCombo = std::make_unique<jf::JComboBox>(m_graph, pidLabels, 230.0f);
    pCombo->setMode(jf::JComboBoxMode::Popup);
    pCombo->setCurrentIndex(pidCatalogIndex(m_config.chartPrimaryPid));
    m_primaryPidCombo = ctrlRow->add(std::move(pCombo));

    ctrlRow->add(std::make_unique<jf::JLabel>(m_graph, "Right Axis:", 78.0f));
    auto sCombo = std::make_unique<jf::JComboBox>(m_graph, pidLabels, 230.0f);
    sCombo->setMode(jf::JComboBoxMode::Popup);
    sCombo->setCurrentIndex(pidCatalogIndex(m_config.chartSecondaryPid));
    m_secondaryPidCombo = ctrlRow->add(std::move(sCombo));

    ctrlRow->add(std::make_unique<jf::JLabel>(m_graph, "Window:", 58.0f));
    auto wCombo = std::make_unique<jf::JComboBox>(
        m_graph, std::vector<std::string>{"30 s", "60 s", "180 s", "300 s"}, 90.0f);
    wCombo->setMode(jf::JComboBoxMode::Popup);
    wCombo->setCurrentIndex(std::clamp(m_config.chartWindowIdx, 0, 3));
    m_windowCombo = ctrlRow->add(std::move(wCombo));

    auto pauseBtn = std::make_unique<jf::JButton>(m_graph, "Pause", 84.0f);
    m_pauseChartBtn = ctrlRow->add(std::move(pauseBtn));

    auto clearBtn = std::make_unique<jf::JButton>(m_graph, "Clear", 80.0f);
    clearBtn->onClicked.connect([this] {
        m_chartWidget->chart().clearData();
        m_chartWidget->invalidateChart();
    });
    ctrlRow->add(std::move(clearBtn));

    m_chartPage->add(std::move(ctrlRow));

    m_chartPage->add(std::make_unique<jf::JLabel>(
        m_graph,
        "Telemetry Charts: Pick any two sensors for Left/Right Y-axes (saved automatically). Hover for values, scroll wheel to zoom X-axis, or click Record CSV above.",
        1000.0f));

    m_chartWidget = m_chartPage->add(std::make_unique<ChartWidget>(m_graph, 800.0f, 460.0f));

    m_primaryPidCombo->onIndexChanged.connect([this](int idx) {
        const auto& cat = ObdDecoder::pidCatalog();
        if (idx >= 0 && idx < static_cast<int>(cat.size())) {
            m_config.chartPrimaryPid = cat[static_cast<size_t>(idx)].pid;
            m_config.saveToFile(m_configPath);
            m_session.setPriorityPids(m_config.priorityPids());
            configureChartSeries();
        }
    });
    m_secondaryPidCombo->onIndexChanged.connect([this](int idx) {
        const auto& cat = ObdDecoder::pidCatalog();
        if (idx >= 0 && idx < static_cast<int>(cat.size())) {
            m_config.chartSecondaryPid = cat[static_cast<size_t>(idx)].pid;
            m_config.saveToFile(m_configPath);
            m_session.setPriorityPids(m_config.priorityPids());
            configureChartSeries();
        }
    });
    m_windowCombo->onIndexChanged.connect([this](int idx) {
        static const double kWindows[4] = {30.0, 60.0, 180.0, 300.0};
        if (idx >= 0 && idx < 4) {
            m_config.chartWindowIdx = idx;
            m_config.saveToFile(m_configPath);
            m_chartWidget->chart().setXWindow(kWindows[idx]);
            m_chartWidget->chart().setAutoX(true);
            m_chartWidget->invalidateChart();
        }
    });
    m_pauseChartBtn->onClicked.connect([this] {
        m_chartPaused = !m_chartPaused;
        m_pauseChartBtn->setLabel(m_chartPaused ? "Resume" : "Pause");
    });

    configureChartSeries();
}

void MainWindow::configureChartSeries() {
    if (!m_chartWidget) return;
    auto& c = m_chartWidget->chart();
    c.clearSeries();
    c.setTitle("Live OBD-II Telemetry");
    c.setAutoX(true);
    c.setAutoY(true);
    c.setShowGrid(true);
    c.setShowLegend(true);
    c.setShowAxes(true);

    static const double kWindows[4] = {30.0, 60.0, 180.0, 300.0};
    int wIdx = std::clamp(m_config.chartWindowIdx, 0, 3);
    c.setXWindow(kWindows[wIdx]);

    const PidDefinition* p1 = ObdDecoder::findPid(m_config.chartPrimaryPid);
    const PidDefinition* p2 = ObdDecoder::findPid(m_config.chartSecondaryPid);
    const std::string u1 = m_config.displayUnit(m_config.chartPrimaryPid);
    const std::string u2 = m_config.displayUnit(m_config.chartSecondaryPid);
    const auto& st = jf::JStyle::current();

    std::string l1 = p1 ? (p1->name + " (" + u1 + ")") : "Primary";
    std::string l2 = p2 ? (p2->name + " (" + u2 + ")") : "Secondary";

    m_primarySeries   = c.addSeries(l1, colorFromStyle(st.Accent), 2.2f, true);
    m_secondarySeries = c.addSeries(l2, colorFromStyle(st.Warning), 2.2f, false);
    c.series(m_secondarySeries).secondary = true;
    c.setAxisTitles("Time (s)", u1, u2);
    m_chartWidget->invalidateChart();
}

void MainWindow::buildDtcTab() {
    const float pad = jf::JStyle::current().fieldPadding;

    m_dtcPage = std::make_unique<jf::JContainer>(m_graph);
    m_dtcPage->setLayoutMode(jf::JLayoutMode::Flex)
             ->setDirection(jf::JFlexDirection::Column)
             ->setGap(pad)
             ->setPadding(jf::JEdges(pad))
             ->setAlignItems(jf::JAlignItems::Stretch)
             ->setShrinkStretchyFirst(true);

    auto btnRow = std::make_unique<jf::JContainer>(m_graph);
    btnRow->setLayoutMode(jf::JLayoutMode::Flex)
          ->setDirection(jf::JFlexDirection::JRow)
          ->setGap(pad)
          ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(btnRow->getNodeId()).boundingBox.height = jf::JStyle::current().buttonHeight + 6.0f;
    btnRow->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    auto readBtn = std::make_unique<jf::JButton>(m_graph, "Read Fault Codes & Freeze Frame", 240.0f);
    readBtn->onClicked.connect([this] {
        if (!m_session.isConnected()) {
            jf::JDialog::message("Not Connected",
                "Connect to your ELM327 adapter first:\n\n"
                "1. Plug the ELM327 into the vehicle OBD-II port.\n"
                "2. Turn the ignition key to ON (dash lights lit).\n"
                "3. Select the adapter in the toolbar dropdown and click Connect.");
            return;
        }
        if (!m_lastInfo.ecuResponding) {
            jf::JDialog::message("Vehicle ECU Not Responding",
                "The ELM327 adapter is connected, but the car's ECU is not answering yet.\n\n"
                "Turn the ignition key to ON (dash lights lit) — the app will automatically detect the ECU within 2–3 seconds.");
            return;
        }
        m_win.showStatus("Scanning Mode 03 (Stored), Mode 07 (Pending), Mode 0A (Permanent) & Freeze Frame...", 3000);
        m_session.requestDtcAndFreezeFrame();
    });
    btnRow->add(std::move(readBtn));

    auto clearBtn = std::make_unique<jf::JButton>(m_graph, "Clear DTCs & Reset MIL (Mode 04)", 240.0f);
    clearBtn->onClicked.connect([this] { handleClearDtcsClicked(); });
    btnRow->add(std::move(clearBtn));

    m_dtcSummaryLabel = btnRow->add(std::make_unique<jf::JLabel>(m_graph, "Connect with ignition ON to scan fault codes.", 460.0f));
    m_dtcPage->add(std::move(btnRow));

    m_dtcPage->add(std::make_unique<jf::JLabel>(
        m_graph,
        "How to clear codes: Turn engine OFF, switch ignition to ON (dash lights lit, 0 RPM), then click Clear DTCs. "
        "Stored = confirmed fault (MIL ON)  |  Pending = seen once  |  Permanent = clears only after drive cycle.",
        980.0f));

    auto dtcGrid = std::make_unique<jf::JDataGrid>(
        m_graph, std::vector<std::string>{"Code", "Status", "Description"});
    dtcGrid->setColumnWidths({110.f, 120.f, 680.f});
    dtcGrid->setColumnsResizable(true);
    dtcGrid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    dtcGrid->setVSizePolicy(jf::JSizePolicyMode::Expanding, 2);
    dtcGrid->onSelectionChanged.connect([this](int row) {
        if (!m_dtcDetailLabel) return;
        if (row < 0 || row >= static_cast<int>(m_lastDtcs.size())) {
            m_dtcDetailLabel->setText("Tip: Select a fault code row above to inspect its status and clearing guidance.");
            return;
        }
        const auto& d = m_lastDtcs[static_cast<size_t>(row)];
        std::string hint;
        switch (d.status) {
            case DtcStatus::Stored:
                hint = "Confirmed fault (turns Check Engine Light ON). Clears via Mode 04 with ignition ON & engine OFF; returns immediately if hardware fault is still active.";
                break;
            case DtcStatus::Pending:
                hint = "Intermittent/first-trip fault detected once. Clears via Mode 04 or automatically if not seen on the next drive cycle.";
                break;
            case DtcStatus::Permanent:
                hint = "Emissions-critical fault locked by ECU. Cannot be wiped with Mode 04 — clears automatically once the ECU's monitor passes after repair.";
                break;
        }
        m_dtcDetailLabel->setText(d.code + " [" + dtcStatusName(d.status) + "]: " + d.description + "  —  " + hint);
    });
    m_dtcGrid = m_dtcPage->add(std::move(dtcGrid));

    m_dtcDetailLabel = m_dtcPage->add(std::make_unique<jf::JLabel>(
        m_graph, "Tip: Select a fault code row above to inspect its status and clearing guidance.", 980.0f));

    m_ffHeaderLabel = m_dtcPage->add(std::make_unique<jf::JLabel>(m_graph, "Freeze Frame (snapshot recorded when fault triggered): None", 700.0f));

    auto ffGrid = std::make_unique<jf::JDataGrid>(
        m_graph, std::vector<std::string>{"Parameter", "Captured Value", "Unit"});
    ffGrid->setColumnWidths({320.f, 160.f, 120.f});
    ffGrid->setColumnAlignments({
        jf::JDataGrid::ColAlign::Left,
        jf::JDataGrid::ColAlign::Right,
        jf::JDataGrid::ColAlign::Left
    });
    ffGrid->setColumnsResizable(true);
    ffGrid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    ffGrid->setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    m_ffGrid = m_dtcPage->add(std::move(ffGrid));
}

void MainWindow::buildReadinessTab() {
    const float pad = jf::JStyle::current().fieldPadding;

    m_readinessPage = std::make_unique<jf::JContainer>(m_graph);
    m_readinessPage->setLayoutMode(jf::JLayoutMode::Flex)
                   ->setDirection(jf::JFlexDirection::Column)
                   ->setGap(pad)
                   ->setPadding(jf::JEdges(pad))
                   ->setAlignItems(jf::JAlignItems::Stretch)
                   ->setShrinkStretchyFirst(true);

    auto topRow = std::make_unique<jf::JContainer>(m_graph);
    topRow->setLayoutMode(jf::JLayoutMode::Flex)
          ->setDirection(jf::JFlexDirection::JRow)
          ->setGap(pad)
          ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(topRow->getNodeId()).boundingBox.height = jf::JStyle::current().buttonHeight + 6.0f;
    topRow->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    auto refreshBtn = std::make_unique<jf::JButton>(m_graph, "Refresh Readiness & VIN", 190.0f);
    refreshBtn->onClicked.connect([this] {
        if (m_session.isConnected()) {
            m_session.requestVehicleInfo();
            m_session.requestReadiness();
            m_win.showStatus("Refreshing Mode 01 Readiness & Mode 09 ECU info...", 2500);
        } else {
            m_win.showStatus("Connect to an adapter first.", 2500);
        }
    });
    topRow->add(std::move(refreshBtn));

    m_milStatusLabel = topRow->add(std::make_unique<jf::JLabel>(m_graph, "MIL Status: Unknown", 520.0f));
    m_readinessPage->add(std::move(topRow));

    m_readinessPage->add(std::make_unique<jf::JLabel>(
        m_graph,
        "Emissions Readiness: Monitors track self-tests run by the ECU. Clearing DTCs resets monitors to 'Not Ready' until a normal drive cycle completes.",
        980.0f));

    auto vGrid = std::make_unique<jf::JDataGrid>(
        m_graph, std::vector<std::string>{"Vehicle / Adapter Field", "Value"});
    vGrid->setColumnWidths({240.f, 640.f});
    vGrid->setColumnsResizable(true);
    vGrid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    vGrid->setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    m_vehicleInfoGrid = m_readinessPage->add(std::move(vGrid));

    auto rGrid = std::make_unique<jf::JDataGrid>(
        m_graph, std::vector<std::string>{"Emissions Readiness Monitor", "Availability", "Status"});
    rGrid->setColumnWidths({320.f, 160.f, 220.f});
    rGrid->setColumnsResizable(true);
    rGrid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    rGrid->setVSizePolicy(jf::JSizePolicyMode::Expanding, 2);
    m_readinessGrid = m_readinessPage->add(std::move(rGrid));
}

void MainWindow::buildConsoleTab() {
    const float pad = jf::JStyle::current().fieldPadding;

    m_consolePage = std::make_unique<jf::JContainer>(m_graph);
    m_consolePage->setLayoutMode(jf::JLayoutMode::Flex)
                 ->setDirection(jf::JFlexDirection::Column)
                 ->setGap(pad)
                 ->setPadding(jf::JEdges(pad))
                 ->setAlignItems(jf::JAlignItems::Stretch)
                 ->setShrinkStretchyFirst(true);

    auto quickRow = std::make_unique<jf::JContainer>(m_graph);
    quickRow->setLayoutMode(jf::JLayoutMode::Flex)
            ->setDirection(jf::JFlexDirection::JRow)
            ->setGap(pad)
            ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(quickRow->getNodeId()).boundingBox.height = jf::JStyle::current().buttonHeight + 6.0f;
    quickRow->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    quickRow->add(std::make_unique<jf::JLabel>(m_graph, "Quick Cmd:", 82.0f));
    const char* presets[] = {"ATI", "ATRV", "ATDP", "0100", "0101", "03", "0902"};
    for (const char* cmd : presets) {
        std::string cmdStr(cmd);
        auto b = std::make_unique<jf::JButton>(m_graph, cmdStr, 64.0f);
        b->onClicked.connect([this, cmdStr] {
            if (!m_session.isConnected()) {
                appendConsole("! Not connected.");
                return;
            }
            appendConsole("> " + cmdStr);
            m_session.sendRawCommand(cmdStr);
        });
        quickRow->add(std::move(b));
    }

    auto clearLogBtn = std::make_unique<jf::JButton>(m_graph, "Clear Output", 104.0f);
    clearLogBtn->onClicked.connect([this] { m_consoleLog->setText(""); });
    quickRow->add(std::move(clearLogBtn));

    m_consolePage->add(std::move(quickRow));

    m_consolePage->add(std::make_unique<jf::JLabel>(
        m_graph,
        "Raw ELM327 Terminal: AT commands talk to the dongle (ATI=firmware, ATRV=battery V, ATDP=protocol). Hex commands talk to the ECU (010C=RPM, 0105=Coolant, 03=Read DTCs, 04=Clear DTCs).",
        980.0f));

    auto logView = std::make_unique<jf::JTextArea>(m_graph, "Raw ELM327 AT / OBD-II replies appear here...", 800.0f, 400.0f);
    logView->setReadOnly(true);
    logView->setMouseSelection(true);
    logView->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    logView->setVSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    m_consoleLog = m_consolePage->add(std::move(logView));

    auto inputRow = std::make_unique<jf::JContainer>(m_graph);
    inputRow->setLayoutMode(jf::JLayoutMode::Flex)
            ->setDirection(jf::JFlexDirection::JRow)
            ->setGap(pad)
            ->setAlignItems(jf::JAlignItems::Center);
    m_graph.getLayout(inputRow->getNodeId()).boundingBox.height = jf::JStyle::current().controlHeight + 6.0f;
    inputRow->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    auto line = std::make_unique<jf::JLineEdit>(m_graph, "Enter AT or OBD-II hex command (e.g. ATI, ATRV, 010C, 03)...", 540.0f);
    line->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    line->onReturnPressed.connect([this] { sendConsoleInput(); });
    m_consoleInput = inputRow->add(std::move(line));

    auto sendBtn = std::make_unique<jf::JButton>(m_graph, "Send", 84.0f);
    sendBtn->onClicked.connect([this] { sendConsoleInput(); });
    inputRow->add(std::move(sendBtn));

    m_consolePage->add(std::move(inputRow));
}

void MainWindow::buildSettingsTab() {
    const float pad = jf::JStyle::current().fieldPadding;

    m_settingsPage = std::make_unique<jf::JContainer>(m_graph);
    m_settingsPage->setLayoutMode(jf::JLayoutMode::Flex)
                  ->setDirection(jf::JFlexDirection::Column)
                  ->setGap(pad)
                  ->setPadding(jf::JEdges(pad))
                  ->setAlignItems(jf::JAlignItems::Stretch);

    auto makeRow = [&](float extraH = 6.0f) {
        auto row = std::make_unique<jf::JContainer>(m_graph);
        row->setLayoutMode(jf::JLayoutMode::Flex)
           ->setDirection(jf::JFlexDirection::JRow)
           ->setGap(pad)
           ->setAlignItems(jf::JAlignItems::Center);
        m_graph.getLayout(row->getNodeId()).boundingBox.height = jf::JStyle::current().controlHeight + extraH;
        row->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);
        return row;
    };

    // ---- Section 1: Display Units ----
    m_settingsPage->add(std::make_unique<jf::JLabel>(
        m_graph, "Display Units (applies immediately to Dashboard gauges, Sensor tables, Monitors, and Telemetry Charts):", 900.0f));

    auto unitRow = makeRow();
    unitRow->add(std::make_unique<jf::JLabel>(m_graph, "Temperature:", 86.0f));
    auto tCombo = std::make_unique<jf::JComboBox>(m_graph, std::vector<std::string>{"Celsius (C)", "Fahrenheit (F)"}, 130.0f);
    tCombo->setMode(jf::JComboBoxMode::Popup);
    m_tempUnitCombo = unitRow->add(std::move(tCombo));

    unitRow->add(std::make_unique<jf::JLabel>(m_graph, "Speed:", 50.0f));
    auto sCombo = std::make_unique<jf::JComboBox>(m_graph, std::vector<std::string>{"km/h", "mph"}, 95.0f);
    sCombo->setMode(jf::JComboBoxMode::Popup);
    m_speedUnitCombo = unitRow->add(std::move(sCombo));

    unitRow->add(std::make_unique<jf::JLabel>(m_graph, "Boost / MAP:", 86.0f));
    auto pCombo = std::make_unique<jf::JComboBox>(m_graph, std::vector<std::string>{"kPa", "bar", "psi"}, 95.0f);
    pCombo->setMode(jf::JComboBoxMode::Popup);
    m_pressUnitCombo = unitRow->add(std::move(pCombo));

    unitRow->add(std::make_unique<jf::JLabel>(m_graph, "Fuel Rail:", 68.0f));
    auto rCombo = std::make_unique<jf::JComboBox>(m_graph, std::vector<std::string>{"kPa", "MPa", "bar", "psi"}, 95.0f);
    rCombo->setMode(jf::JComboBoxMode::Popup);
    m_railUnitCombo = unitRow->add(std::move(rCombo));
    m_settingsPage->add(std::move(unitRow));

    // ---- Section 2: Appearance ----
    m_settingsPage->add(std::make_unique<jf::JLabel>(m_graph, "Appearance & Readability (switch for bright sunlight or low-glare night driving):", 750.0f));
    auto appRow = makeRow();
    appRow->add(std::make_unique<jf::JLabel>(m_graph, "Theme:", 56.0f));
    auto thCombo = std::make_unique<jf::JComboBox>(
        m_graph, std::vector<std::string>{"Dark (Default)", "Sunlight High-Contrast", "Night Red (Low Glare)"}, 210.0f);
    thCombo->setMode(jf::JComboBoxMode::Popup);
    m_themeCombo = appRow->add(std::move(thCombo));

    appRow->add(std::make_unique<jf::JLabel>(m_graph, "UI Scale:", 64.0f));
    auto scCombo = std::make_unique<jf::JComboBox>(
        m_graph, std::vector<std::string>{"85%", "100%", "115%", "125%", "140%"}, 95.0f);
    scCombo->setMode(jf::JComboBoxMode::Popup);
    m_scaleCombo = appRow->add(std::move(scCombo));
    m_settingsPage->add(std::move(appRow));

    // ---- Section 3: Customizable 8 Dashboard Gauge Slots ----
    m_settingsPage->add(std::make_unique<jf::JLabel>(
        m_graph, "Live Dashboard Gauge Slots (choose any sensor for each of the 8 radial gauges; assigned gauges are fast-polled):", 960.0f));

    std::vector<std::string> pidLabels;
    for (const auto& def : ObdDecoder::pidCatalog()) {
        pidLabels.push_back(def.id + " - " + def.name);
    }

    auto slotGrid = std::make_unique<jf::JContainer>(m_graph);
    slotGrid->setLayoutMode(jf::JLayoutMode::Grid)
            ->setColumns(4)
            ->setGap(pad * 0.75f);
    m_graph.getLayout(slotGrid->getNodeId()).minHeight = 90.0f;
    slotGrid->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    slotGrid->setVSizePolicy(jf::JSizePolicyMode::Fixed, 0);

    for (size_t i = 0; i < 8; ++i) {
        auto cell = std::make_unique<jf::JContainer>(m_graph);
        cell->setLayoutMode(jf::JLayoutMode::Flex)
            ->setDirection(jf::JFlexDirection::Column)
            ->setGap(2.0f)
            ->setAlignItems(jf::JAlignItems::Stretch);
        cell->add(std::make_unique<jf::JLabel>(m_graph, "Gauge " + std::to_string(i + 1) + ":", 90.0f));
        auto cb = std::make_unique<jf::JComboBox>(m_graph, pidLabels, 220.0f);
        cb->setMode(jf::JComboBoxMode::Popup);
        cb->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
        m_gaugeSlotCombos[i] = cell->add(std::move(cb));
        slotGrid->add(std::move(cell));
    }
    m_settingsPage->add(std::move(slotGrid));

    // ---- Section 4: Connection, Logging, Alerts & Updates ----
    m_settingsPage->add(std::make_unique<jf::JLabel>(m_graph, "Connection, Logging, Alerts & Updates:", 500.0f));

    auto chkRow1 = makeRow(4.0f);
    m_autoConnectChk    = chkRow1->add(std::make_unique<jf::JCheckBox>(m_graph, "Auto-connect last adapter on startup", 265.0f));
    m_autoCsvConnectChk = chkRow1->add(std::make_unique<jf::JCheckBox>(m_graph, "Auto-start CSV on connect", 215.0f));
    m_autoCsvAlertChk   = chkRow1->add(std::make_unique<jf::JCheckBox>(m_graph, "Auto-start CSV on alert", 200.0f));
    m_alertBeepChk      = chkRow1->add(std::make_unique<jf::JCheckBox>(m_graph, "Audible alert beep", 160.0f));
    m_settingsPage->add(std::move(chkRow1));

    auto chkRow2 = makeRow(4.0f);
    m_checkUpdatesChk = chkRow2->add(std::make_unique<jf::JCheckBox>(m_graph, "Check GitHub for updates on startup", 265.0f));
    m_betaUpdatesChk  = chkRow2->add(std::make_unique<jf::JCheckBox>(m_graph, "Include beta pre-releases", 210.0f));
    chkRow2->add(std::make_unique<jf::JLabel>(m_graph, "RFCOMM Ch:", 88.0f));
    auto rfCombo = std::make_unique<jf::JComboBox>(m_graph, std::vector<std::string>{"1", "2", "3", "4"}, 64.0f);
    rfCombo->setMode(jf::JComboBoxMode::Popup);
    m_rfcommChCombo = chkRow2->add(std::move(rfCombo));

    chkRow2->add(std::make_unique<jf::JLabel>(m_graph, "Serial Baud:", 86.0f));
    auto bdCombo = std::make_unique<jf::JComboBox>(m_graph, std::vector<std::string>{"38400", "115200", "9600", "57600"}, 96.0f);
    bdCombo->setMode(jf::JComboBoxMode::Popup);
    m_serialBaudCombo = chkRow2->add(std::move(bdCombo));
    m_settingsPage->add(std::move(chkRow2));

    auto dirRow = makeRow();
    dirRow->add(std::make_unique<jf::JLabel>(m_graph, "CSV Log Folder:", 110.0f));
    auto dirEdit = std::make_unique<jf::JLineEdit>(m_graph, "/home/user/ELM327-logs", 460.0f);
    dirEdit->setHSizePolicy(jf::JSizePolicyMode::Expanding, 1);
    m_csvDirEdit = dirRow->add(std::move(dirEdit));
    m_settingsPage->add(std::move(dirRow));

    // ---- Action buttons ----
    auto actRow = makeRow();
    auto saveBtn = std::make_unique<jf::JButton>(m_graph, "Apply & Save All Settings", 200.0f);
    saveBtn->onClicked.connect([this] { saveSettingsFromUi(); });
    actRow->add(std::move(saveBtn));

    auto resetBtn = std::make_unique<jf::JButton>(m_graph, "Reset All Defaults", 150.0f);
    resetBtn->onClicked.connect([this] {
        jf::JDialog::confirm(
            "Reset All Settings to Defaults?",
            "This restores default metric units, theme, 100% scale, default 8 gauge slots, and connection preferences.",
            [this] {
                m_config.resetDefaults();
                m_config.saveToFile(m_configPath);
                applyThemeAndScale();
                loadConfigIntoSettingsUi();
                applyAllConfigToUi();
                m_win.showStatus("All settings restored to defaults.", 3000);
            });
    });
    actRow->add(std::move(resetBtn));
    m_settingsPage->add(std::move(actRow));
}

void MainWindow::loadConfigIntoSettingsUi() {
    if (m_tempUnitCombo)  m_tempUnitCombo->setCurrentIndex(static_cast<int>(m_config.tempUnit));
    if (m_speedUnitCombo) m_speedUnitCombo->setCurrentIndex(static_cast<int>(m_config.speedUnit));
    if (m_pressUnitCombo) m_pressUnitCombo->setCurrentIndex(static_cast<int>(m_config.pressureUnit));
    if (m_railUnitCombo)  m_railUnitCombo->setCurrentIndex(static_cast<int>(m_config.railPressureUnit));
    if (m_themeCombo)     m_themeCombo->setCurrentIndex(static_cast<int>(m_config.theme));

    if (m_scaleCombo) {
        static const int kScales[5] = {85, 100, 115, 125, 140};
        int best = 1;
        for (int i = 0; i < 5; ++i) if (kScales[i] == m_config.uiScalePercent) best = i;
        m_scaleCombo->setCurrentIndex(best);
    }

    for (size_t i = 0; i < 8; ++i) {
        if (m_gaugeSlotCombos[i]) {
            m_gaugeSlotCombos[i]->setCurrentIndex(pidCatalogIndex(m_config.gaugePids[i]));
        }
    }

    if (m_autoConnectChk)    m_autoConnectChk->setChecked(m_config.autoConnectOnStartup);
    if (m_autoCsvConnectChk) m_autoCsvConnectChk->setChecked(m_config.autoRecordCsvOnConnect);
    if (m_autoCsvAlertChk)   m_autoCsvAlertChk->setChecked(m_config.autoRecordCsvOnAlert);
    if (m_alertBeepChk)      m_alertBeepChk->setChecked(m_config.audibleAlertBeep);
    if (m_checkUpdatesChk)   m_checkUpdatesChk->setChecked(m_config.checkUpdatesOnStartup);
    if (m_betaUpdatesChk)    m_betaUpdatesChk->setChecked(m_config.includeBetaUpdates);
    if (m_rfcommChCombo)     m_rfcommChCombo->setCurrentIndex(std::clamp(m_config.rfcommChannel - 1, 0, 3));
    if (m_serialBaudCombo) {
        int bIdx = 0;
        if (m_config.serialBaud == 115200) bIdx = 1;
        else if (m_config.serialBaud == 9600) bIdx = 2;
        else if (m_config.serialBaud == 57600) bIdx = 3;
        m_serialBaudCombo->setCurrentIndex(bIdx);
    }
    if (m_csvDirEdit) m_csvDirEdit->setText(m_config.csvLogDirectory);
}

void MainWindow::saveSettingsFromUi() {
    m_config.tempUnit         = static_cast<TempUnit>(std::clamp(m_tempUnitCombo->currentIndex(), 0, 1));
    m_config.speedUnit        = static_cast<SpeedUnit>(std::clamp(m_speedUnitCombo->currentIndex(), 0, 1));
    m_config.pressureUnit     = static_cast<PressureUnit>(std::clamp(m_pressUnitCombo->currentIndex(), 0, 2));
    m_config.railPressureUnit = static_cast<RailPressureUnit>(std::clamp(m_railUnitCombo->currentIndex(), 0, 3));
    m_config.theme            = static_cast<ThemePreset>(std::clamp(m_themeCombo->currentIndex(), 0, 2));

    static const int kScales[5] = {85, 100, 115, 125, 140};
    m_config.uiScalePercent = kScales[std::clamp(m_scaleCombo->currentIndex(), 0, 4)];

    const auto& cat = ObdDecoder::pidCatalog();
    for (size_t i = 0; i < 8; ++i) {
        int idx = m_gaugeSlotCombos[i]->currentIndex();
        if (idx >= 0 && idx < static_cast<int>(cat.size())) {
            if (m_config.gaugePids[i] != cat[static_cast<size_t>(idx)].pid) {
                m_config.gaugePids[i] = cat[static_cast<size_t>(idx)].pid;
                if (m_gauges[i]) m_gauges[i]->clearValue();
            }
        }
    }

    m_config.autoConnectOnStartup   = m_autoConnectChk->isChecked();
    m_config.autoRecordCsvOnConnect = m_autoCsvConnectChk->isChecked();
    m_config.autoRecordCsvOnAlert   = m_autoCsvAlertChk->isChecked();
    m_config.audibleAlertBeep       = m_alertBeepChk->isChecked();
    m_config.checkUpdatesOnStartup  = m_checkUpdatesChk->isChecked();
    m_config.includeBetaUpdates     = m_betaUpdatesChk->isChecked();
    m_config.rfcommChannel          = std::clamp(m_rfcommChCombo->currentIndex() + 1, 1, 4);

    static const int kBauds[4] = {38400, 115200, 9600, 57600};
    m_config.serialBaud = kBauds[std::clamp(m_serialBaudCombo->currentIndex(), 0, 3)];

    if (!m_csvDirEdit->text().empty()) {
        m_config.csvLogDirectory = m_csvDirEdit->text();
    }

    m_config.saveToFile(m_configPath);
    applyThemeAndScale();
    applyAllConfigToUi();
    refreshBanner();
    m_win.showStatus("Settings saved -> " + m_configPath, 3500);
}

void MainWindow::wireSessionCallbacks() {
    m_session.onStateChanged = [this](ElmSession::State s, std::string msg) {
        m_statusSummary = msg;
        m_win.setStatusText(msg);
        appendConsole("[status] " + msg);
        switch (s) {
            case ElmSession::State::Connected:
                m_lastError.clear();
                m_connectBtn->setLabel("Disconnect");
                if (m_config.autoRecordCsvOnConnect && !m_session.isCsvLogging() && m_lastInfo.ecuResponding) {
                    if (m_session.startCsvLogging(m_config.csvLogDirectory)) {
                        m_csvBtn->setLabel("Stop CSV");
                        appendConsole("[csv] Auto-recording -> " + m_session.csvFilePath());
                    }
                }
                break;
            case ElmSession::State::Connecting:
                m_lastError.clear();
                m_connectBtn->setLabel("Cancel");
                break;
            case ElmSession::State::Disconnected:
                m_lastError.clear();
                m_connectBtn->setLabel("Connect");
                m_csvBtn->setLabel("Record CSV");
                m_lastPollHz = 0.0;
                m_hasRpm = false;
                m_lastRpm = 0.0;
                m_lastInfo = VehicleInfo{};
                m_lastSamples.clear();
                m_monitors.resetRuntime();
                refreshMonitorsTable();
                break;
            case ElmSession::State::Error:
                m_lastError = msg;
                m_connectBtn->setLabel("Connect");
                m_csvBtn->setLabel("Record CSV");
                m_lastPollHz = 0.0;
                m_hasRpm = false;
                m_lastRpm = 0.0;
                m_lastInfo = VehicleInfo{};
                jf::JDialog::message("Connection Error", msg);
                break;
        }
        refreshBanner();
    };

    m_session.onVehicleInfo = [this](VehicleInfo info) {
        updateVehicleDisplay(info);
        if (info.hasBatteryVolts) {
            for (size_t i = 0; i < 8; ++i) {
                if (m_config.gaugePids[i] == 0x42 && m_gauges[i]) {
                    m_gauges[i]->setValue(m_config.toDisplayValue(0x42, info.batteryVolts));
                }
            }
            std::vector<AlertEvent> ev;
            m_monitors.evaluateBatteryVoltage(info.batteryVolts, ev);
            appendAlertEvents(ev);
            refreshMonitorsTable();
        }
        if (info.ecuResponding && m_config.autoRecordCsvOnConnect && !m_session.isCsvLogging()) {
            if (m_session.startCsvLogging(m_config.csvLogDirectory)) {
                m_csvBtn->setLabel("Stop CSV");
                appendConsole("[csv] Auto-recording -> " + m_session.csvFilePath());
            }
        }
        refreshBanner();
    };

    m_session.onLiveBatch = [this](std::vector<LiveSample> samples, double pollHz) {
        updateLiveDisplay(samples, pollHz);
    };

    m_session.onDtcReport = [this](std::vector<DtcCode> dtcs, FreezeFrame ff) {
        updateDtcDisplay(dtcs, ff);
        refreshBanner();
    };

    m_session.onClearResult = [this](bool accepted, std::string msg) {
        m_win.showStatus(msg, accepted ? 5000 : 8000);
        if (accepted) {
            m_justClearedDtcs = true;
            m_banner->setBanner(StatusBannerWidget::Severity::Success,
                                "Fault codes cleared & Check Engine Light reset!",
                                "ECU replied 44 (OK). Re-scanning ECU to confirm no active faults remain...");
        } else {
            m_justClearedDtcs = false;
            if (m_dtcSummaryLabel) m_dtcSummaryLabel->setText(msg);
            m_banner->setBanner(StatusBannerWidget::Severity::Danger,
                                "ECU refused to clear fault codes",
                                msg);
            jf::JDialog::message("Could Not Clear Fault Codes", msg);
        }
    };

    m_session.onReadiness = [this](ReadinessReport report) {
        updateReadinessDisplay(report);
        refreshBanner();
    };

    m_session.onRawReply = [this](std::string cmd, std::string reply, bool ok) {
        appendConsole(std::string(ok ? "< " : "! ") + "[" + cmd + "] " + ObdDecoder::cleanAtReply(reply));
    };
}

void MainWindow::refreshDevices(bool runActiveBtScan) {
    if (m_scanning.exchange(true)) return;

    if (m_scanThread.joinable()) m_scanThread.join();
    m_scanBtn->setLabel(runActiveBtScan ? "Scanning..." : "Refresh");
    if (runActiveBtScan) {
        m_win.showStatus("Scanning Bluetooth via BlueZ for 5 seconds...", 5500);
    }

    m_scanThread = std::thread([this, runActiveBtScan] {
        std::string err;
        auto btDevices = runActiveBtScan
            ? BluetoothDiscovery::scan(5000, &err)
            : BluetoothDiscovery::listDevices(&err);
        auto serialNodes = BluetoothDiscovery::listSerialNodes();

        jf::JMainThreadDispatcher::instance().post([this, btDevices = std::move(btDevices),
                                                    serialNodes = std::move(serialNodes), err] {
            m_scanning.store(false);
            m_scanBtn->setLabel("Scan BT");
            populateTargetCombo(btDevices, serialNodes);
            if (!err.empty()) {
                m_win.showStatus("Bluetooth note: " + err, 4000);
            } else {
                m_win.showStatus("Found " + std::to_string(btDevices.size()) + " Bluetooth device(s), " +
                                 std::to_string(serialNodes.size()) + " serial port(s).", 3500);
            }
            if (!m_startupAutoConnectDone) {
                m_startupAutoConnectDone = true;
                if (m_config.autoConnectOnStartup && !m_targets.empty() && !m_session.isConnected()) {
                    toggleConnection();
                }
            }
        });
    });
}

void MainWindow::populateTargetCombo(const std::vector<BluetoothDeviceInfo>& btDevices,
                                     const std::vector<std::string>& serialNodes) {
    m_targets.clear();
    std::vector<std::string> labels;

    for (const auto& d : btDevices) {
        std::string tag = d.paired ? "Paired" : "Nearby";
        if (d.kind == BtTransportKind::Ble) {
            ConnectionTarget t{TargetKind::BluetoothBle,
                               "[BLE] " + d.name + " (" + d.address + ") [" + tag + "]",
                               d.address, d.objectPath};
            labels.push_back(t.label);
            m_targets.push_back(std::move(t));
        } else if (d.kind == BtTransportKind::Dual) {
            ConnectionTarget tc{TargetKind::BluetoothClassic,
                                "[BT Classic] " + d.name + " (" + d.address + ") [" + tag + "]",
                                d.address, d.objectPath};
            labels.push_back(tc.label);
            m_targets.push_back(std::move(tc));

            ConnectionTarget tb{TargetKind::BluetoothBle,
                                "[BLE] " + d.name + " (" + d.address + ") [" + tag + "]",
                                d.address, d.objectPath};
            labels.push_back(tb.label);
            m_targets.push_back(std::move(tb));
        } else {
            ConnectionTarget t{TargetKind::BluetoothClassic,
                               "[BT Classic] " + d.name + " (" + d.address + ") [" + tag + "]",
                               d.address, d.objectPath};
            labels.push_back(t.label);
            m_targets.push_back(std::move(t));
        }
    }

    for (const auto& node : serialNodes) {
        ConnectionTarget t{TargetKind::SerialPort, "[Serial] " + node, node, {}};
        labels.push_back(t.label);
        m_targets.push_back(std::move(t));
    }

    {
        ConnectionTarget sim{TargetKind::Simulator, "[Simulator] Built-in ELM327 v1.5 ECU", "sim", {}};
        labels.push_back(sim.label);
        m_targets.push_back(std::move(sim));
    }

    m_targetCombo->setItems(labels);

    // Restore last used adapter if present in list
    int selectIdx = 0;
    if (!m_config.lastTargetAddress.empty()) {
        for (size_t i = 0; i < m_targets.size(); ++i) {
            if (m_targets[i].addressOrPath == m_config.lastTargetAddress &&
                static_cast<int>(m_targets[i].kind) == m_config.lastTargetKind) {
                selectIdx = static_cast<int>(i);
                break;
            }
        }
    }
    m_targetCombo->setCurrentIndex(selectIdx);
}

void MainWindow::toggleConnection() {
    if (m_session.state() == ElmSession::State::Connected ||
        m_session.state() == ElmSession::State::Connecting) {
        m_session.disconnect();
        return;
    }

    int idx = m_targetCombo->currentIndex();
    if (idx < 0 || idx >= static_cast<int>(m_targets.size())) return;

    const auto& target = m_targets[static_cast<size_t>(idx)];
    m_config.lastTargetKind    = static_cast<int>(target.kind);
    m_config.lastTargetAddress = target.addressOrPath;
    m_config.saveToFile(m_configPath);

    std::unique_ptr<IElmTransport> transport;
    switch (target.kind) {
        case TargetKind::Simulator:
            transport = std::make_unique<SimulatorTransport>();
            break;
        case TargetKind::BluetoothClassic:
            transport = std::make_unique<RfcommTransport>(target.addressOrPath,
                                                          static_cast<uint8_t>(m_config.rfcommChannel));
            break;
        case TargetKind::BluetoothBle:
            transport = std::make_unique<BleTransport>(target.addressOrPath, target.bluezPath);
            break;
        case TargetKind::SerialPort:
            transport = std::make_unique<SerialTransport>(target.addressOrPath,
                                                          toSerialBaud(m_config.serialBaud));
            break;
    }

    m_session.setPriorityPids(m_config.priorityPids());
    m_chartWidget->chart().clearData();
    m_session.connect(std::move(transport));
}

void MainWindow::toggleCsvLogging() {
    if (m_session.isCsvLogging()) {
        std::string path = m_session.csvFilePath();
        size_t rows = m_session.csvRowCount();
        m_session.stopCsvLogging();
        m_csvBtn->setLabel("Record CSV");
        m_win.showStatus("Saved " + std::to_string(rows) + " rows to " + path, 5000);
        appendConsole("[csv] Stopped recording -> " + path);
    } else {
        if (!m_session.isConnected()) {
            m_win.showStatus("Connect to an adapter before starting CSV recording.", 3000);
            return;
        }
        if (m_session.startCsvLogging(m_config.csvLogDirectory)) {
            m_csvBtn->setLabel("Stop CSV");
            m_win.showStatus("Recording CSV to " + m_session.csvFilePath(), 4000);
            appendConsole("[csv] Recording -> " + m_session.csvFilePath());
        } else {
            m_win.showStatus("Failed to open CSV log file in " + m_config.csvLogDirectory, 3500);
        }
    }
}

void MainWindow::updateLiveDisplay(const std::vector<LiveSample>& samples, double pollHz) {
    m_lastSamples = samples;
    m_lastPollHz  = pollHz;

    std::vector<std::vector<std::string>> rows;
    rows.reserve(samples.size());

    for (const auto& s : samples) {
        const double dispVal = m_config.toDisplayValue(s.pid, s.value);
        const double dispMin = m_config.toDisplayValue(s.pid, s.minSeen);
        const double dispMax = m_config.toDisplayValue(s.pid, s.maxSeen);
        const int    dec     = m_config.displayDecimals(s.pid);
        const std::string u  = m_config.displayUnit(s.pid);

        if (s.pid == 0x0C) {
            const bool wasRunning = m_hasRpm && m_lastRpm > 100.0;
            const bool nowRunning = s.value > 100.0;
            m_lastRpm = s.value;
            m_hasRpm  = true;
            if (wasRunning != nowRunning) refreshBanner();
        }

        // Feed any configured Dashboard gauge matching this PID
        for (size_t i = 0; i < 8; ++i) {
            if (!m_gauges[i]) continue;
            const uint8_t slotPid = m_config.gaugePids[i];
            if (slotPid == s.pid) {
                m_gauges[i]->setValue(dispVal);
            } else if ((slotPid == 0x49 && s.pid == 0x11) || (slotPid == 0x11 && s.pid == 0x49)) {
                // Automatic diesel Pedal D <-> gasoline Throttle fallback if the other PID isn't present
                const PidDefinition* d = ObdDecoder::findPid(s.pid);
                if (d) m_gauges[i]->setLabel(d->name);
                m_gauges[i]->setValue(dispVal);
            }
        }

        // Feed live scrolling chart in active display units
        if (!m_chartPaused) {
            if (s.pid == m_config.chartPrimaryPid && m_primarySeries >= 0) {
                m_chartWidget->chart().addPoint(m_primarySeries, s.timestampSec, dispVal);
            }
            if (s.pid == m_config.chartSecondaryPid && m_secondarySeries >= 0) {
                m_chartWidget->chart().addPoint(m_secondarySeries, s.timestampSec, dispVal);
            }
        }

        char pidHex[8];
        std::snprintf(pidHex, sizeof(pidHex), "01 %02X", s.pid);
        rows.push_back({
            pidHex,
            s.name,
            fmtNum(dispVal, dec),
            fmtNum(dispMin, dec),
            fmtNum(dispMax, dec),
            u
        });
    }

    m_sensorGrid->setRows(rows);
    if (!m_chartPaused) {
        m_chartWidget->invalidateChart();
    }

    std::vector<AlertEvent> newEvents;
    const AlertLevel prevHighest = m_monitors.highestActiveLevel();
    m_monitors.evaluate(samples, newEvents);
    appendAlertEvents(newEvents);
    refreshMonitorsTable();
    if (!newEvents.empty() || m_monitors.highestActiveLevel() != prevHighest) {
        refreshBanner();
    }
}

void MainWindow::updateVehicleDisplay(const VehicleInfo& info) {
    m_lastInfo = info;
    std::vector<std::vector<std::string>> rows = {
        {"Adapter Firmware (ATI)",       info.adapterId.empty() ? "--" : info.adapterId},
        {"Active Protocol (ATDP)",       info.protocol.empty() ? "--" : info.protocol},
        {"Vehicle Identification (VIN)", info.vin.empty() ? "Not reported by ECU" : info.vin},
        {"ECU Name (Mode 09 0A)",        info.ecuName.empty() ? "--" : info.ecuName},
        {"Battery Voltage (ATRV)",       info.hasBatteryVolts ? (fmtNum(info.batteryVolts, 2) + " V") : "--"},
        {"Supported Mode 01 PIDs",       std::to_string(info.supportedPids.size())}
    };
    m_vehicleInfoGrid->setRows(rows);
}

void MainWindow::updateDtcDisplay(const std::vector<DtcCode>& dtcs, const FreezeFrame& ff) {
    const auto& st = jf::JStyle::current();
    m_lastDtcs = dtcs;
    m_lastDtcCount = static_cast<int>(dtcs.size());

    std::vector<std::vector<std::string>> rows;
    std::vector<jf::JDataGrid::RowTint> tints;
    rows.reserve(dtcs.size());
    tints.reserve(dtcs.size());

    int storedCnt = 0, pendingCnt = 0, permCnt = 0;
    for (const auto& d : dtcs) {
        rows.push_back({d.code, dtcStatusName(d.status), d.description});
        if (d.status == DtcStatus::Stored) {
            ++storedCnt;
            tints.push_back({st.Danger[0], st.Danger[1], st.Danger[2], 45});
        } else if (d.status == DtcStatus::Pending) {
            ++pendingCnt;
            tints.push_back({st.Warning[0], st.Warning[1], st.Warning[2], 45});
        } else {
            ++permCnt;
            tints.push_back({st.Accent[0], st.Accent[1], st.Accent[2], 40});
        }
    }

    if (rows.empty()) {
        rows.push_back({"--", "Clean", "No Diagnostic Trouble Codes reported."});
        tints.push_back({st.Success[0], st.Success[1], st.Success[2], 35});
        m_dtcSummaryLabel->setText(m_justClearedDtcs ? "All fault codes cleared! ECU reports 0 codes." : "No fault codes found.");
        if (m_justClearedDtcs) {
            jf::JDialog::message("Fault Codes Cleared",
                "Success! The ECU cleared all stored & pending fault codes and reset the Check Engine Light (MIL).\n\n"
                "Note: Emissions readiness monitors have also been reset to 'Not Ready' until a normal drive cycle completes.");
            m_justClearedDtcs = false;
        }
    } else {
        m_dtcSummaryLabel->setText(
            "Found " + std::to_string(dtcs.size()) + " code(s): " +
            std::to_string(storedCnt) + " stored, " +
            std::to_string(pendingCnt) + " pending, " +
            std::to_string(permCnt) + " permanent.");
        if (m_justClearedDtcs) {
            jf::JDialog::message("Clear Completed — Active Faults Remain",
                "The ECU accepted the clear (44), but " + std::to_string(dtcs.size()) +
                " fault code(s) returned immediately.\n\n"
                "This usually means a hard active electrical/sensor fault is still present (or a Permanent emissions code that only clears after a passing drive cycle).");
            m_justClearedDtcs = false;
        }
    }

    m_dtcGrid->setRows(rows);
    m_dtcGrid->setRowTints(std::move(tints));

    if (ff.triggerDtc.empty()) {
        m_ffHeaderLabel->setText("Freeze Frame (snapshot recorded when fault triggered): None stored");
        m_ffGrid->setRows({});
    } else {
        m_ffHeaderLabel->setText("Freeze Frame Trigger: " + ff.triggerDtc + " — " + ff.triggerDesc);
        std::vector<std::vector<std::string>> ffRows;
        for (const auto& item : ff.items) {
            ffRows.push_back({item.name, item.valueStr, item.unit});
        }
        m_ffGrid->setRows(ffRows);
    }
}

void MainWindow::updateReadinessDisplay(const ReadinessReport& report) {
    const auto& st = jf::JStyle::current();
    m_milOn = report.milOn;

    std::string milTxt = std::string("MIL (Check Engine Light): ") +
        (report.milOn ? "ON" : "OFF") +
        "  |  ECU DTC Count: " + std::to_string(report.dtcCount) +
        "  |  Ignition: " + (report.compressionIgnition ? "Compression (Diesel)" : "Spark (Gasoline)");
    m_milStatusLabel->setText(milTxt);

    std::vector<std::vector<std::string>> rows;
    std::vector<jf::JDataGrid::RowTint> tints;
    std::vector<uint8_t> enabledFlags;

    for (const auto& m : report.monitors) {
        std::string avail = m.supported ? "Supported" : "N/A";
        std::string status = !m.supported ? "--" : (m.complete ? "Ready / Complete" : "Not Ready / Incomplete");
        rows.push_back({m.name, avail, status});
        enabledFlags.push_back(m.supported ? 1 : 0);
        if (!m.supported) {
            tints.push_back({0, 0, 0, 0});
        } else if (m.complete) {
            tints.push_back({st.Success[0], st.Success[1], st.Success[2], 38});
        } else {
            tints.push_back({st.Warning[0], st.Warning[1], st.Warning[2], 45});
        }
    }

    m_readinessGrid->setRows(rows);
    m_readinessGrid->setRowTints(std::move(tints));
    m_readinessGrid->setEnabledFlags(std::move(enabledFlags));
}

void MainWindow::appendConsole(const std::string& line) {
    if (!m_consoleLog) return;
    m_consoleLog->appendText(line + "\n");
    if (m_consoleLog->text().size() > 32768) {
        m_consoleLog->dropFront(m_consoleLog->text().size() - 24576);
    }
}

void MainWindow::sendConsoleInput() {
    std::string cmd = m_consoleInput->text();
    if (cmd.empty()) return;
    m_consoleInput->setText("");

    if (!m_session.isConnected()) {
        appendConsole("! Not connected to an ELM327 adapter.");
        return;
    }
    appendConsole("> " + cmd);
    m_session.sendRawCommand(cmd);
}

void MainWindow::handleClearDtcsClicked() {
    if (!m_session.isConnected()) {
        jf::JDialog::message("Not Connected",
            "Connect to your ELM327 adapter first before clearing fault codes.");
        return;
    }
    if (!m_lastInfo.ecuResponding) {
        jf::JDialog::message("Vehicle Ignition Off / ECU Asleep",
            "The ELM327 adapter is connected, but the vehicle ECU is not responding.\n\n"
            "Turn the ignition key to ON (dash lights lit, engine OFF), wait 2–3 seconds for the banner to turn green, then click Clear DTCs again.");
        return;
    }
    if (m_hasRpm && m_lastRpm > 100.0) {
        jf::JDialog::message("Turn Engine OFF Before Clearing DTCs",
            "The engine is currently running (" + fmtNum(m_lastRpm, 0) + " RPM).\n\n"
            "Most vehicle ECUs refuse to clear fault codes while the engine is running (error 7F 04 22: Conditions Not Correct).\n\n"
            "1. Turn the engine OFF.\n"
            "2. Turn the ignition key back to ON (dash lights lit, 0 RPM).\n"
            "3. Click 'Clear DTCs & Reset MIL (Mode 04)' again.");
        return;
    }

    jf::JDialogOptions opts;
    opts.okLabel = "Clear DTCs";
    opts.cancelLabel = "Cancel";
    jf::JDialog::confirm(
        "Clear All Fault Codes (Mode 04)?",
        "This will erase all stored & pending fault codes, clear the freeze frame, turn off the Check Engine Light (MIL), and reset emissions readiness monitors.\n\n"
        "Make sure the ignition is ON and the engine is OFF.",
        [this] {
            m_win.showStatus("Sending Mode 04 (Clear DTCs & Reset MIL)...", 4000);
            m_banner->setBanner(StatusBannerWidget::Severity::Info,
                                "Clearing fault codes (Mode 04)...",
                                "Waiting for ECU confirmation (44)...");
            m_session.requestClearDtcs();
        },
        {},
        opts);
}

void MainWindow::showQuickStartGuide() {
    jf::JDialog::message(
        "ELM327 OBD-II Quick Start Guide",
        "1. CONNECTING:\n"
        "   - Plug your Bluetooth ELM327 dongle into the car's OBD-II port.\n"
        "   - Pair once in Ubuntu Bluetooth settings (PIN: 1234 or 0000).\n"
        "   - Turn ignition ON, select adapter in toolbar, click Connect.\n\n"
        "2. CONFIGURING UNITS, GAUGES & WARNINGS:\n"
        "   - Open 'Settings' to switch Units (C/F, km/h/mph, kPa/bar/psi/MPa), Theme (Dark / Sunlight / Night Red), UI Scale, all 8 Dashboard gauges, and Auto-Connect.\n"
        "   - Open 'Monitors & Alerts' to customize per-sensor Min/Max scales, Low/High Warn & Danger thresholds, add/remove sensors, or pick a Preset.\n\n"
        "3. CLEARING FAULT CODES (DTCs):\n"
        "   - Always turn the ENGINE OFF with IGNITION ON (0 RPM).\n"
        "   - Open 'Fault Codes (DTCs)' and click 'Clear DTCs & Reset MIL (Mode 04)'.");
}

void MainWindow::refreshBanner() {
    if (!m_banner) return;
    const auto st = m_session.state();

    if (st == ElmSession::State::Error) {
        m_banner->setBanner(
            StatusBannerWidget::Severity::Danger,
            "Connection Failed",
            m_lastError.empty() ? "Check adapter power, Bluetooth range, and pairing (PIN 1234 / 0000)." : m_lastError);
        return;
    }

    if (st == ElmSession::State::Connecting) {
        m_banner->setBanner(
            StatusBannerWidget::Severity::Info,
            m_statusSummary,
            "Keep ignition ON and stay within Bluetooth range of the ELM327 dongle.");
        return;
    }

    if (st == ElmSession::State::Disconnected) {
        m_banner->setBanner(
            StatusBannerWidget::Severity::Info,
            "Not Connected — Ready to Diagnose",
            "1. Plug ELM327 into OBD-II port   2. Turn ignition ON (engine OFF to clear codes)   3. Pick adapter above & click Connect (customize Units/Gauges in Settings).");
        return;
    }

    if (!m_lastInfo.ecuResponding) {
        std::string head = "ELM327 Adapter Ready (" +
            (m_lastInfo.adapterId.empty() ? std::string("ELM327") : m_lastInfo.adapterId) +
            (m_lastInfo.hasBatteryVolts ? (", " + fmtNum(m_lastInfo.batteryVolts, 1) + " V") : "") +
            ") — Waiting for Vehicle ECU";
        m_banner->setBanner(
            StatusBannerWidget::Severity::Warning,
            head,
            "Vehicle ECU did not reply yet (" +
            (m_lastInfo.ecuStatusDetail.empty() ? std::string("UNABLE TO CONNECT") : m_lastInfo.ecuStatusDetail) +
            "). Turn ignition key to ON (dash lights lit) — live data will start automatically.");
        return;
    }

    std::string head = "Connected to Vehicle ECU";
    if (!m_lastInfo.protocol.empty()) head += "  —  " + m_lastInfo.protocol;
    if (!m_lastInfo.vin.empty())      head += "  |  VIN: " + m_lastInfo.vin;

    std::string alertMsg;
    const AlertLevel activeLvl  = m_monitors.highestActiveLevel(&alertMsg);
    std::string latchedMsg;
    const AlertLevel latchedLvl = m_monitors.highestLatchedLevel(&latchedMsg);

    if (activeLvl == AlertLevel::Danger) {
        m_banner->setBanner(StatusBannerWidget::Severity::Danger,
                            "MONITOR DANGER ALERT — " + alertMsg,
                            "Check 'Monitors & Alerts' tab or Live Dashboard immediately!");
        return;
    }
    if (activeLvl == AlertLevel::Warning) {
        m_banner->setBanner(StatusBannerWidget::Severity::Warning,
                            "MONITOR WARNING — " + alertMsg,
                            "Check 'Monitors & Alerts' tab to inspect thresholds or acknowledge.");
        return;
    }
    if (latchedLvl != AlertLevel::Ok) {
        m_banner->setBanner(
            latchedLvl == AlertLevel::Danger ? StatusBannerWidget::Severity::Danger : StatusBannerWidget::Severity::Warning,
            "Latched Monitor Alert — " + latchedMsg,
            "Value returned to normal range. Open 'Monitors & Alerts' and click 'Acknowledge Alerts' to clear.");
        return;
    }

    if (m_milOn || m_lastDtcCount > 0) {
        std::string detail = std::string(m_milOn ? "Check Engine Light (MIL) is ON  |  " : "") +
            std::to_string(m_lastDtcCount) + " fault code(s) found. Open 'Fault Codes (DTCs)' to inspect or clear (turn engine OFF, key ON to clear).";
        m_banner->setBanner(StatusBannerWidget::Severity::Warning, head, detail);
    } else {
        std::string detail = "Check Engine Light (MIL): OFF  |  0 fault codes  |  All monitors OK  |  " +
            std::to_string(m_lastInfo.supportedPids.size()) + " supported PIDs";
        if (m_hasRpm && m_lastRpm > 100.0) {
            detail += "  |  Engine running (" + fmtNum(m_lastRpm, 0) + " RPM)";
        } else {
            detail += "  |  Ignition ON (Engine OFF)";
        }
        m_banner->setBanner(StatusBannerWidget::Severity::Success, head, detail);
    }
}

void MainWindow::applyMonitorRulesToGauges() {
    for (size_t i = 0; i < 8; ++i) {
        if (!m_gauges[i]) continue;
        const uint8_t pid = m_config.gaugePids[i];
        const PidDefinition* def = ObdDecoder::findPid(pid);
        if (!def) continue;
        m_gauges[i]->configureForPid(*def, m_monitors.findRule(pid), m_config);
    }
}

void MainWindow::refreshMonitorsTable() {
    if (!m_monitorGrid) return;
    const auto& st = jf::JStyle::current();

    std::vector<std::vector<std::string>> rows;
    std::vector<jf::JDataGrid::RowTint> tints;
    rows.reserve(m_monitors.rules().size());
    tints.reserve(m_monitors.rules().size());

    for (const auto& r : m_monitors.rules()) {
        const MonitorRuntimeState* rt = m_monitors.runtimeState(r.pid);
        const int dec = m_config.displayDecimals(r.pid);
        const std::string u = m_config.displayUnit(r.pid);

        auto cvt = [&](double si) { return fmtNum(m_config.toDisplayValue(r.pid, si), dec); };

        std::string liveStr = (rt && rt->hasValue) ? (cvt(rt->lastValue) + " " + u) : "--";

        std::string statusStr = "Off";
        AlertLevel effective = AlertLevel::Ok;
        if (r.enabled) {
            if (!rt || !rt->hasValue) {
                statusStr = "Waiting";
            } else {
                effective = std::max(rt->currentLevel, rt->latchedLevel);
                if (rt->currentLevel == AlertLevel::Danger)       statusStr = "DANGER";
                else if (rt->currentLevel == AlertLevel::Warning) statusStr = "WARN";
                else if (rt->latchedLevel == AlertLevel::Danger)  statusStr = "LATCH DNG";
                else if (rt->latchedLevel == AlertLevel::Warning) statusStr = "LATCH WRN";
                else                                              statusStr = "OK";
            }
        }

        std::string rangeStr = cvt(r.minRange) + " .. " + cvt(r.maxRange) + " " + u;
        std::string lowStr   = r.hasLow  ? (cvt(r.lowWarn)  + " / " + cvt(r.lowDanger))  : "--";
        std::string highStr  = r.hasHigh ? (cvt(r.highWarn) + " / " + cvt(r.highDanger)) : "--";
        std::string peakStr  = (rt && rt->latchedLevel != AlertLevel::Ok)
            ? (cvt(rt->latchedValue) + " " + u)
            : "--";

        rows.push_back({r.name, r.enabled ? "ON" : "Off", liveStr, statusStr, rangeStr, lowStr, highStr, peakStr});

        if (!r.enabled) {
            tints.push_back({0, 0, 0, 0});
        } else if (effective == AlertLevel::Danger) {
            tints.push_back({st.Danger[0], st.Danger[1], st.Danger[2], 55});
        } else if (effective == AlertLevel::Warning) {
            tints.push_back({st.Warning[0], st.Warning[1], st.Warning[2], 50});
        } else if (rt && rt->hasValue) {
            tints.push_back({st.Success[0], st.Success[1], st.Success[2], 25});
        } else {
            tints.push_back({0, 0, 0, 0});
        }
    }

    m_monitorGrid->setRows(rows);
    m_monitorGrid->setRowTints(std::move(tints));
}

void MainWindow::loadRuleIntoEditor(int ruleIdx) {
    const auto& rules = m_monitors.rules();
    if (ruleIdx < 0 || ruleIdx >= static_cast<int>(rules.size())) return;
    m_selectedRuleIdx = ruleIdx;
    const auto& r = rules[static_cast<size_t>(ruleIdx)];
    const std::string u = m_config.displayUnit(r.pid);

    if (m_ruleEditTitle)      m_ruleEditTitle->setText("Editing: " + r.name + " (" + u + ")");
    if (m_ruleEnabledChk)     m_ruleEnabledChk->setChecked(r.enabled);
    if (m_ruleHasLowChk)      m_ruleHasLowChk->setChecked(r.hasLow);
    if (m_ruleHasHighChk)     m_ruleHasHighChk->setChecked(r.hasHigh);
    if (m_ruleMinSpin)        m_ruleMinSpin->setValue(m_config.toDisplayValue(r.pid, r.minRange));
    if (m_ruleMaxSpin)        m_ruleMaxSpin->setValue(m_config.toDisplayValue(r.pid, r.maxRange));
    if (m_ruleLowWarnSpin)    m_ruleLowWarnSpin->setValue(m_config.toDisplayValue(r.pid, r.lowWarn));
    if (m_ruleLowDangerSpin)  m_ruleLowDangerSpin->setValue(m_config.toDisplayValue(r.pid, r.lowDanger));
    if (m_ruleHighWarnSpin)   m_ruleHighWarnSpin->setValue(m_config.toDisplayValue(r.pid, r.highWarn));
    if (m_ruleHighDangerSpin) m_ruleHighDangerSpin->setValue(m_config.toDisplayValue(r.pid, r.highDanger));
}

void MainWindow::saveEditorIntoRule() {
    auto& rules = m_monitors.rules();
    if (m_selectedRuleIdx < 0 || m_selectedRuleIdx >= static_cast<int>(rules.size())) return;
    auto& r = rules[static_cast<size_t>(m_selectedRuleIdx)];

    r.enabled    = m_ruleEnabledChk->isChecked();
    r.hasLow     = m_ruleHasLowChk->isChecked();
    r.hasHigh    = m_ruleHasHighChk->isChecked();
    r.minRange   = m_config.fromDisplayValue(r.pid, m_ruleMinSpin->value());
    r.maxRange   = std::max(r.minRange + 0.1, m_config.fromDisplayValue(r.pid, m_ruleMaxSpin->value()));
    r.lowWarn    = m_config.fromDisplayValue(r.pid, m_ruleLowWarnSpin->value());
    r.lowDanger  = m_config.fromDisplayValue(r.pid, m_ruleLowDangerSpin->value());
    r.highWarn   = m_config.fromDisplayValue(r.pid, m_ruleHighWarnSpin->value());
    r.highDanger = m_config.fromDisplayValue(r.pid, m_ruleHighDangerSpin->value());

    m_monitors.saveToFile(m_monitorsPath);
    applyMonitorRulesToGauges();
    refreshMonitorsTable();
    refreshBanner();
    m_win.showStatus("Saved monitor rule for " + r.name + " -> " + m_monitorsPath, 3500);
}

void MainWindow::appendAlertEvents(const std::vector<AlertEvent>& events) {
    if (events.empty()) return;

    if (m_config.audibleAlertBeep) {
        std::fputc('\a', stderr);
        std::fflush(stderr);
    }

    if (m_config.autoRecordCsvOnAlert && m_session.isConnected() && !m_session.isCsvLogging()) {
        if (m_session.startCsvLogging(m_config.csvLogDirectory)) {
            m_csvBtn->setLabel("Stop CSV");
            appendConsole("[csv] Auto-recording triggered by monitor alert -> " + m_session.csvFilePath());
        }
    }

    if (!m_alertLog) return;
    for (const auto& ev : events) {
        std::string tag = (ev.level == AlertLevel::Danger) ? "[DANGER] " : "[WARN]   ";
        m_alertLog->appendText("[" + ev.timestamp + "] " + tag + ev.message + "\n");
    }
}

} // namespace elm
