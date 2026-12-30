#include "obd/AppConfig.h"
#include "obd/CsvLogger.h"
#include "obd/DtcDatabase.h"
#include "obd/MonitorConfig.h"
#include "obd/ObdDecoder.h"
#include "transport/SimulatorTransport.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace elm;

namespace {

bool approx(double a, double b, double eps = 0.05) {
    return std::fabs(a - b) <= eps;
}

void testPidDecoding() {
    // RPM: 41 0C 1A F8 -> (0x1A*256 + 0xF8)/4 = 6904/4 = 1726.0
    {
        auto bytes = ObdDecoder::parseResponseBytes("41 0C 1A F8", 0x41, 0x0C);
        double rpm = 0.0;
        assert(ObdDecoder::decodePidValue(0x0C, bytes, rpm));
        assert(approx(rpm, 1726.0));
    }
    // Unspaced (ATS0) Coolant Temp: 410581 -> 0x81 - 40 = 89 C
    {
        auto bytes = ObdDecoder::parseResponseBytes("SEARCHING...\r410581\r", 0x41, 0x05);
        double ect = 0.0;
        assert(ObdDecoder::decodePidValue(0x05, bytes, ect));
        assert(approx(ect, 89.0));
    }
    // STFT: 41 06 80 -> 0.0%
    {
        auto bytes = ObdDecoder::parseResponseBytes("41 06 80", 0x41, 0x06);
        double stft = 99.0;
        assert(ObdDecoder::decodePidValue(0x06, bytes, stft));
        assert(approx(stft, 0.0));
    }
    // Supported PIDs bitmask: 41 00 BE 3F A8 13
    {
        auto bytes = ObdDecoder::parseResponseBytes("41 00 BE 3F A8 13", 0x41, 0x00);
        auto pids = ObdDecoder::decodeSupportedPids(0x00, bytes);
        assert(!pids.empty());
        assert(pids.front() == 0x01);
        assert(pids.back() == 0x20);
    }
}

void testDtcDecoding() {
    assert(ObdDecoder::decodeDtcPair(0x01, 0x71) == "P0171");
    assert(ObdDecoder::decodeDtcPair(0x41, 0x23) == "C0123");
    assert(ObdDecoder::decodeDtcPair(0x82, 0x10) == "B0210");
    assert(ObdDecoder::decodeDtcPair(0xC1, 0x00) == "U0100");
    assert(ObdDecoder::decodeDtcPair(0x00, 0x00).empty());

    // CAN response with count byte: 43 02 01 71 03 00
    auto dtcs = ObdDecoder::decodeDtcResponse("43 02 01 71 03 00", DtcStatus::Stored);
    assert(dtcs.size() == 2);
    assert(dtcs[0].code == "P0171");
    assert(dtcs[1].code == "P0300");
    assert(DtcDatabase::lookup("P0171").find("Lean") != std::string::npos);

    // Unspaced Mode 07 pending
    auto pend = ObdDecoder::decodeDtcResponse("47010420", DtcStatus::Pending);
    assert(pend.size() == 1);
    assert(pend[0].code == "P0420");
    assert(pend[0].status == DtcStatus::Pending);

    // Real vehicle ISO-TP multi-frame Mode 03 with 4 DTCs + CAN zero padding:
    // 00A = 10 bytes: 43 04 0093 0340 0404 0401
    auto realDtcs = ObdDecoder::decodeDtcResponse(
        "00A\r0: 430400930340\r1: 04040401000000\r", DtcStatus::Stored);
    assert(realDtcs.size() == 4);
    assert(realDtcs[0].code == "P0093");
    assert(realDtcs[1].code == "P0340");
    assert(realDtcs[2].code == "P0404");
    assert(realDtcs[3].code == "P0401");
    assert(DtcDatabase::lookup("P0093").find("Large Leak") != std::string::npos);

    // Diesel Fuel Rail Gauge Pressure (PID 0x23): 03 DC -> 988 * 10 = 9880 kPa
    auto railBytes = ObdDecoder::parseResponseBytes("412303DC", 0x41, 0x23);
    double railKpa = 0.0;
    assert(ObdDecoder::decodePidValue(0x23, railBytes, railKpa));
    assert(approx(railKpa, 9880.0));

    // ISO 14229 Negative Response decoding: 7F 04 22 -> Conditions Not Correct
    uint8_t sid = 0, nrc = 0;
    std::string reason;
    assert(ObdDecoder::decodeNegativeResponse("7F0422", sid, nrc, reason));
    assert(sid == 0x04 && nrc == 0x22);
    assert(reason.find("engine OFF") != std::string::npos);
    assert(!ObdDecoder::decodeNegativeResponse("44", sid, nrc, reason));
}

void testMultiFrameVinAndReadiness() {
    std::string rawVin =
        "014\r"
        "0: 49 02 01 4A 54 32\r"
        "1: 42 46 32 32 4B 31 57\r"
        "2: 30 31 32 33 34 35 36";
    std::string vin = ObdDecoder::decodeMode09Ascii(rawVin, 0x02);
    assert(vin == "JT2BF22K1W0123456");

    auto rdBytes = ObdDecoder::parseResponseBytes("41 01 82 07 E5 04", 0x41, 0x01);
    ReadinessReport rep;
    assert(ObdDecoder::decodeReadiness(rdBytes, rep));
    assert(rep.milOn);
    assert(rep.dtcCount == 2);
    assert(!rep.compressionIgnition);
    assert(rep.monitors.size() >= 10);

    double volts = 0.0;
    assert(ObdDecoder::parseBatteryVoltage("14.2V", volts));
    assert(approx(volts, 14.2));
}

void testSimulatorAndCsv() {
    SimulatorTransport sim;
    assert(sim.open());

    std::string reply;
    assert(sim.exchange("ATZ", reply));
    assert(reply.find("ELM327") != std::string::npos);

    assert(sim.exchange("010C", reply));
    auto rpmBytes = ObdDecoder::parseResponseBytes(reply, 0x41, 0x0C);
    double rpm = 0.0;
    assert(ObdDecoder::decodePidValue(0x0C, rpmBytes, rpm));
    assert(rpm > 500.0 && rpm < 6000.0);

    assert(sim.exchange("03", reply));
    auto dtcs = ObdDecoder::decodeDtcResponse(reply, DtcStatus::Stored);
    assert(dtcs.size() == 2);

    assert(sim.exchange("04", reply));
    assert(sim.exchange("03", reply));
    auto dtcsAfter = ObdDecoder::decodeDtcResponse(reply, DtcStatus::Stored);
    assert(dtcsAfter.empty());

    // CSV logger test
    CsvLogger csv;
    std::string tmpDir = "/tmp/elm327_test_logs";
    assert(csv.start(tmpDir, {0x0C, 0x05}));
    std::unordered_map<uint8_t, LiveSample> map;
    map[0x0C] = {0x0C, "RPM", "Engine RPM", "rpm", 1500.0, 1500.0, 1500.0, 1.0, true};
    map[0x05] = {0x05, "COOLANT", "Coolant", "C", 88.5, 88.5, 88.5, 1.0, true};
    csv.writeRow(1.25, map);
    std::string path = csv.filePath();
    csv.stop();

    std::ifstream ifs(path);
    std::string header, row;
    assert(std::getline(ifs, header));
    assert(std::getline(ifs, row));
    assert(header.find("RPM(rpm)") != std::string::npos);
    assert(row.find("1500") != std::string::npos);
    std::filesystem::remove_all(tmpDir);
}

void testMonitorsAndPersistence() {
    MonitorConfig mc;
    mc.applyPreset(MonitorPreset::DieselBreakIn);
    assert(mc.findRule(0x05) != nullptr);
    assert(mc.findRule(0x23) != nullptr);
    assert(mc.findRule(0x42) != nullptr);

    // Coolant 98 C -> HIGH WARN (>= 96), then 106 C -> HIGH DANGER (>= 104), then 88 C -> Ok (but latched Danger!)
    std::vector<AlertEvent> ev;
    mc.evaluate({{0x05, "COOLANT", "Coolant", "C", 98.0, 98.0, 98.0, 1.0, true}}, ev);
    assert(mc.highestActiveLevel() == AlertLevel::Warning);
    assert(ev.size() == 1);

    ev.clear();
    mc.evaluate({{0x05, "COOLANT", "Coolant", "C", 106.0, 98.0, 106.0, 2.0, true}}, ev);
    assert(mc.highestActiveLevel() == AlertLevel::Danger);
    assert(ev.size() == 1);

    ev.clear();
    mc.evaluate({{0x05, "COOLANT", "Coolant", "C", 88.0, 88.0, 106.0, 3.0, true}}, ev);
    assert(mc.highestActiveLevel() == AlertLevel::Ok);
    assert(mc.highestLatchedLevel() == AlertLevel::Danger);

    mc.acknowledgeLatched();
    assert(mc.highestLatchedLevel() == AlertLevel::Ok);

    // Low battery voltage alert (< 11.7V -> Danger)
    ev.clear();
    mc.evaluateBatteryVoltage(11.4, ev);
    assert(mc.highestActiveLevel() == AlertLevel::Danger);
    assert(ev.size() == 1);

    // JSON round-trip persistence
    mc.findRule(0x05)->highWarn = 94.5;
    const std::string cfgPath = "/tmp/elm327_test_monitors.json";
    assert(mc.saveToFile(cfgPath));

    MonitorConfig mc2;
    mc2.applyPreset(MonitorPreset::PetrolStd);
    assert(mc2.loadFromFile(cfgPath));
    assert(approx(mc2.findRule(0x05)->highWarn, 94.5));
    std::filesystem::remove(cfgPath);

    // Dynamic add / remove monitor rules
    int addedIdx = mc2.addRuleForPid(0x33); // Baro
    assert(addedIdx >= 0 && mc2.findRule(0x33) != nullptr);
    assert(mc2.removeRule(static_cast<size_t>(addedIdx)));
    assert(mc2.findRule(0x33) == nullptr);
}

void testAppConfigAndUnits() {
    AppConfig cfg;
    cfg.tempUnit = TempUnit::Fahrenheit;
    cfg.speedUnit = SpeedUnit::Mph;
    cfg.pressureUnit = PressureUnit::Psi;
    cfg.railPressureUnit = RailPressureUnit::Mpa;
    cfg.gaugePids[1] = 0x0F; // IAT in slot 2
    cfg.theme = ThemePreset::SunlightHighContrast;
    cfg.uiScalePercent = 115;
    cfg.autoConnectOnStartup = true;

    // 100 C -> 212 F round-trip
    assert(approx(cfg.toDisplayValue(0x05, 100.0), 212.0));
    assert(approx(cfg.fromDisplayValue(0x05, 212.0), 100.0));
    assert(cfg.displayUnit(0x05) == "F");

    // 100 km/h -> 62.137 mph
    assert(approx(cfg.toDisplayValue(0x0D, 100.0), 62.14, 0.05));
    assert(cfg.displayUnit(0x0D) == "mph");

    // 100 kPa MAP -> 14.50 psi
    assert(approx(cfg.toDisplayValue(0x0B, 100.0), 14.50, 0.05));
    assert(cfg.displayUnit(0x0B) == "psi");

    // 100,000 kPa Rail -> 100.0 MPa
    assert(approx(cfg.toDisplayValue(0x23, 100000.0), 100.0));
    assert(cfg.displayUnit(0x23) == "MPa");

    const std::string p = "/tmp/elm327_test_appconfig.json";
    assert(cfg.saveToFile(p));
    AppConfig loaded;
    assert(loaded.loadFromFile(p));
    assert(loaded.tempUnit == TempUnit::Fahrenheit);
    assert(loaded.railPressureUnit == RailPressureUnit::Mpa);
    assert(loaded.gaugePids[1] == 0x0F);
    assert(loaded.theme == ThemePreset::SunlightHighContrast);
    assert(loaded.uiScalePercent == 115);
    assert(loaded.autoConnectOnStartup);
    std::filesystem::remove(p);
}

} // namespace

int main() {
    testPidDecoding();
    testDtcDecoding();
    testMultiFrameVinAndReadiness();
    testSimulatorAndCsv();
    testMonitorsAndPersistence();
    testAppConfigAndUnits();
    std::cout << "[test_obd] All OBD-II decoder, monitor, config/units, simulator & CSV tests PASSED.\n";
    return 0;
}
