#include "ElmSession.h"
#include "DtcDatabase.h"
#include "ObdDecoder.h"

#include <j/core/Log.h>
#include <j/core/MainThreadDispatcher.h>

#include <algorithm>
#include <cstdio>

namespace elm {

namespace {

std::string formatPidCmd(uint8_t mode, uint8_t pid) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02X%02X", mode, pid);
    return buf;
}

std::string formatValue(double v, int decimals) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

} // namespace

ElmSession::~ElmSession() {
    disconnect();
}

void ElmSession::postState(State s, const std::string& msg) {
    m_state.store(s);
    if (onStateChanged) {
        auto cb = onStateChanged;
        jf::JMainThreadDispatcher::instance().post([cb, s, msg] { cb(s, msg); });
    }
}

void ElmSession::connect(std::unique_ptr<IElmTransport> transport) {
    disconnect();
    if (!transport) return;

    m_stop.store(false);
    m_polling.store(true);
    {
        std::lock_guard<std::mutex> lk(m_taskMx);
        m_tasks.clear();
    }
    postState(State::Connecting, "Connecting to " + transport->description() + "...");
    m_worker = std::thread(&ElmSession::workerLoop, this, std::move(transport));
}

void ElmSession::disconnect() {
    m_stop.store(true);
    m_taskCv.notify_all();
    if (m_worker.joinable()) {
        m_worker.join();
    }
    m_csv.stop();
    if (m_state.load() != State::Disconnected) {
        postState(State::Disconnected, "Disconnected");
    }
}

void ElmSession::requestDtcAndFreezeFrame() {
    {
        std::lock_guard<std::mutex> lk(m_taskMx);
        m_tasks.push_back({TaskKind::ReadDtcs, {}});
    }
    m_taskCv.notify_one();
}

void ElmSession::requestClearDtcs() {
    {
        std::lock_guard<std::mutex> lk(m_taskMx);
        m_tasks.push_back({TaskKind::ClearDtcs, {}});
    }
    m_taskCv.notify_one();
}

void ElmSession::requestReadiness() {
    {
        std::lock_guard<std::mutex> lk(m_taskMx);
        m_tasks.push_back({TaskKind::ReadReadiness, {}});
    }
    m_taskCv.notify_one();
}

void ElmSession::requestVehicleInfo() {
    {
        std::lock_guard<std::mutex> lk(m_taskMx);
        m_tasks.push_back({TaskKind::ReadVehicleInfo, {}});
    }
    m_taskCv.notify_one();
}

void ElmSession::sendRawCommand(const std::string& command) {
    if (command.empty()) return;
    {
        std::lock_guard<std::mutex> lk(m_taskMx);
        m_tasks.push_back({TaskKind::RawCommand, command});
    }
    m_taskCv.notify_one();
}

bool ElmSession::startCsvLogging(const std::string& directory) {
    std::vector<uint8_t> pids;
    {
        std::lock_guard<std::mutex> lk(m_pidMx);
        pids = m_activePids;
    }
    if (pids.empty()) {
        for (const auto& def : ObdDecoder::pidCatalog()) pids.push_back(def.pid);
    }
    return m_csv.start(directory, pids);
}

void ElmSession::stopCsvLogging() {
    m_csv.stop();
}

void ElmSession::resetMinMax() {
    m_resetMinMax.store(true);
}

void ElmSession::setPriorityPids(std::vector<uint8_t> pids) {
    std::lock_guard<std::mutex> lk(m_pidMx);
    m_priorityPids = std::move(pids);
}

bool ElmSession::initializeElm(IElmTransport& t, VehicleInfo& info) {
    std::string reply;
    // Reset ELM327; give ATZ extra time because cheap clones take ~1s to reboot.
    if (!t.exchange("ATZ", reply, 4000)) {
        // Some adapters wake on second ATZ or ATI.
        if (!t.exchange("ATI", reply, 2500)) {
            return false;
        }
    }
    info.adapterId = ObdDecoder::cleanAtReply(reply);

    auto sendAt = [&](const char* cmd, int timeoutMs = 1500) {
        std::string r;
        t.exchange(cmd, r, timeoutMs);
        return ObdDecoder::cleanAtReply(r);
    };

    sendAt("ATE0"); // Echo off
    sendAt("ATL0"); // Linefeeds off
    sendAt("ATS0"); // Spaces off (faster) — decoder handles both spaced & unspaced
    sendAt("ATH0"); // Headers off
    sendAt("ATAT1"); // Adaptive timing auto1
    sendAt("ATSP0", 2500); // Auto-detect vehicle protocol

    if (info.adapterId.empty() || info.adapterId == "OK") {
        info.adapterId = sendAt("ATI");
    }

    std::string rv = sendAt("ATRV");
    double volts = 0.0;
    if (ObdDecoder::parseBatteryVoltage(rv, volts)) {
        info.batteryVolts = volts;
        info.hasBatteryVolts = true;
    }

    return true;
}

void ElmSession::querySupportedPids(IElmTransport& t, VehicleInfo& info) {
    info.supportedPids.clear();
    info.ecuResponding = false;
    info.ecuStatusDetail.clear();

    const uint8_t bases[6] = {0x00, 0x20, 0x40, 0x60, 0x80, 0xA0};
    for (uint8_t base : bases) {
        std::string reply;
        if (!t.exchange(formatPidCmd(0x01, base), reply, 6000)) {
            if (base == 0x00) info.ecuStatusDetail = t.lastError();
            break;
        }
        auto data = ObdDecoder::parseResponseBytes(reply, 0x41, base);
        if (data.size() < 4) {
            if (base == 0x00) info.ecuStatusDetail = ObdDecoder::cleanAtReply(reply);
            break;
        }
        info.ecuResponding = true;
        auto list = ObdDecoder::decodeSupportedPids(base, data);
        bool hasNextBlock = false;
        for (uint8_t p : list) {
            if (p == static_cast<uint8_t>(base + 0x20)) hasNextBlock = true;
            else info.supportedPids.push_back(p);
        }
        if (!hasNextBlock) break;
    }

    // Build active poll list by intersecting ECU supported PIDs with our known PID catalog.
    std::vector<uint8_t> active;
    for (const auto& def : ObdDecoder::pidCatalog()) {
        if (info.ecuResponding &&
            std::find(info.supportedPids.begin(), info.supportedPids.end(), def.pid) != info.supportedPids.end()) {
            active.push_back(def.pid);
        }
    }
    if (info.ecuResponding && active.empty()) {
        // Fallback core PIDs if ECU answered 0100 with an unexpected bitmask.
        active = {0x0C, 0x0D, 0x05, 0x04, 0x11, 0x49, 0x0B, 0x23, 0x0F, 0x10};
    }

    {
        std::lock_guard<std::mutex> lk(m_pidMx);
        m_activePids = active;
    }
}

void ElmSession::queryVehicleInfo(IElmTransport& t, VehicleInfo& info) {
    std::string reply;
    if (t.exchange("ATDP", reply, 2000)) {
        info.protocol = ObdDecoder::cleanAtReply(reply);
    }
    if (t.exchange("ATRV", reply, 1500)) {
        double v = 0.0;
        if (ObdDecoder::parseBatteryVoltage(reply, v)) {
            info.batteryVolts = v;
            info.hasBatteryVolts = true;
        }
    }
    if (t.exchange("0902", reply, 3500)) {
        std::string vin = ObdDecoder::decodeMode09Ascii(reply, 0x02);
        if (!vin.empty()) info.vin = vin;
    }
    if (t.exchange("090A", reply, 3000)) {
        std::string ecu = ObdDecoder::decodeMode09Ascii(reply, 0x0A);
        if (!ecu.empty()) info.ecuName = ecu;
    }

    if (onVehicleInfo) {
        auto cb = onVehicleInfo;
        jf::JMainThreadDispatcher::instance().post([cb, info] { cb(info); });
    }
}

void ElmSession::queryDtcsAndFreezeFrame(IElmTransport& t) {
    std::vector<DtcCode> all;
    std::string reply;

    if (t.exchange("03", reply, 4000)) {
        auto stored = ObdDecoder::decodeDtcResponse(reply, DtcStatus::Stored);
        all.insert(all.end(), stored.begin(), stored.end());
    }
    if (t.exchange("07", reply, 4000)) {
        auto pending = ObdDecoder::decodeDtcResponse(reply, DtcStatus::Pending);
        all.insert(all.end(), pending.begin(), pending.end());
    }
    if (t.exchange("0A", reply, 3000)) {
        auto perm = ObdDecoder::decodeDtcResponse(reply, DtcStatus::Permanent);
        all.insert(all.end(), perm.begin(), perm.end());
    }

    // Freeze frame (Mode 02, frame 00)
    FreezeFrame ff;
    if (t.exchange("020200", reply, 3000)) {
        auto bytes = ObdDecoder::parseResponseBytes(reply, 0x42, 0x02);
        // Mode 02 payload: [frame_num(0x00), dtc_hi, dtc_lo] or [dtc_hi, dtc_lo]
        size_t off = (bytes.size() >= 3 && bytes[0] == 0x00) ? 1 : 0;
        if (bytes.size() >= off + 2) {
            ff.triggerDtc = ObdDecoder::decodeDtcPair(bytes[off], bytes[off + 1]);
            if (!ff.triggerDtc.empty()) {
                ff.triggerDesc = DtcDatabase::lookup(ff.triggerDtc);
            }
        }
    }

    if (!ff.triggerDtc.empty()) {
        const uint8_t ffPids[] = {0x0C, 0x0D, 0x05, 0x04, 0x11, 0x49, 0x0B, 0x23, 0x2C, 0x06, 0x07};
        for (uint8_t pid : ffPids) {
            const PidDefinition* def = ObdDecoder::findPid(pid);
            if (!def) continue;
            char cmd[12];
            std::snprintf(cmd, sizeof(cmd), "02%02X00", pid);
            if (!t.exchange(cmd, reply, 2000)) continue;
            auto bytes = ObdDecoder::parseResponseBytes(reply, 0x42, pid);
            if (bytes.size() >= 2 && bytes[0] == 0x00) {
                bytes.erase(bytes.begin()); // strip frame index 00
            }
            double val = 0.0;
            if (ObdDecoder::decodePidValue(pid, bytes, val)) {
                ff.items.push_back({def->name, formatValue(val, def->decimals), def->unit});
            }
        }
    }

    if (onDtcReport) {
        auto cb = onDtcReport;
        jf::JMainThreadDispatcher::instance().post([cb, all, ff] { cb(all, ff); });
    }
}

void ElmSession::queryReadiness(IElmTransport& t) {
    std::string reply;
    if (!t.exchange("0101", reply, 3000)) return;
    auto bytes = ObdDecoder::parseResponseBytes(reply, 0x41, 0x01);
    ReadinessReport rep;
    if (ObdDecoder::decodeReadiness(bytes, rep) && onReadiness) {
        auto cb = onReadiness;
        jf::JMainThreadDispatcher::instance().post([cb, rep] { cb(rep); });
    }
}

void ElmSession::runTask(IElmTransport& t, const QueuedTask& task, VehicleInfo& info) {
    switch (task.kind) {
        case TaskKind::ReadDtcs:
            queryDtcsAndFreezeFrame(t);
            break;
        case TaskKind::ClearDtcs: {
            std::string reply;
            bool ok = t.exchange("04", reply, 4000);
            std::string clean = ObdDecoder::cleanAtReply(reply);

            uint8_t sid = 0, nrc = 0;
            std::string nrcMsg;
            bool accepted = false;
            std::string summary;

            if (!ok) {
                summary = "Clear DTCs failed: " + t.lastError();
            } else if (ObdDecoder::decodeNegativeResponse(reply, sid, nrc, nrcMsg)) {
                summary = "Clear DTCs refused — " + nrcMsg;
            } else if (clean.find("44") != std::string::npos) {
                accepted = true;
                summary = "DTCs cleared & MIL reset (ECU replied 44).";
            } else {
                summary = "Unexpected reply to Mode 04: " + (clean.empty() ? "(empty)" : clean);
            }

            if (onRawReply) {
                auto cb = onRawReply;
                std::string rawOut = nrcMsg.empty() ? clean : (clean + " (" + nrcMsg + ")");
                jf::JMainThreadDispatcher::instance().post([cb, rawOut, accepted] {
                    cb("04 (Clear DTCs)", rawOut, accepted);
                });
            }
            if (onClearResult) {
                auto cb = onClearResult;
                jf::JMainThreadDispatcher::instance().post([cb, accepted, summary] {
                    cb(accepted, summary);
                });
            }
            if (accepted) {
                // Give ECU NVRAM time to finish wiping codes before re-reading.
                std::this_thread::sleep_for(std::chrono::milliseconds(400));
                queryDtcsAndFreezeFrame(t);
                queryReadiness(t);
            }
            break;
        }
        case TaskKind::ReadReadiness:
            queryReadiness(t);
            break;
        case TaskKind::ReadVehicleInfo:
            queryVehicleInfo(t, info);
            break;
        case TaskKind::RawCommand: {
            std::string reply;
            bool ok = t.exchange(task.payload, reply, 4000);
            if (onRawReply) {
                auto cb = onRawReply;
                std::string cmd = task.payload;
                std::string clean = ok ? reply : ("ERROR: " + t.lastError());
                jf::JMainThreadDispatcher::instance().post([cb, cmd, clean, ok] {
                    cb(cmd, clean, ok);
                });
            }
            break;
        }
    }
}

void ElmSession::workerLoop(std::unique_ptr<IElmTransport> transport) {
    postState(State::Connecting, "Step 1/4: Opening " + transport->description() + "...");
    if (!transport->open()) {
        postState(State::Error, transport->lastError());
        return;
    }

    postState(State::Connecting, "Step 2/4: Initializing ELM327 adapter (ATZ / ATE0 / ATSP0)...");
    VehicleInfo info;
    if (!initializeElm(*transport, info)) {
        std::string err = transport->lastError();
        if (err.empty()) err = "ELM327 adapter did not respond to ATZ/ATI — verify adapter power and pairing.";
        transport->close();
        postState(State::Error, err);
        return;
    }

    postState(State::Connecting, "Step 3/4: Detecting vehicle OBD-II ECU protocol (0100)...");
    querySupportedPids(*transport, info);

    if (info.ecuResponding) {
        postState(State::Connecting, "Step 4/4: Reading VIN, emissions readiness & fault codes...");
        queryVehicleInfo(*transport, info);
        postState(State::Connected, "Connected: " + transport->description());
        queryReadiness(*transport);
        queryDtcsAndFreezeFrame(*transport);
    } else {
        // Adapter answered (e.g. ELM327 v1.5, 12.7V) but vehicle ECU is asleep (ignition OFF).
        if (onVehicleInfo) {
            auto cb = onVehicleInfo;
            jf::JMainThreadDispatcher::instance().post([cb, info] { cb(info); });
        }
        postState(State::Connected, "Adapter ready (" + info.adapterId + ") — waiting for vehicle ignition ON...");
    }

    std::unordered_map<uint8_t, LiveSample> sampleMap;
    const auto startTime = std::chrono::steady_clock::now();
    auto lastVoltPoll = startTime;
    auto lastBatchEmit = startTime;
    auto lastWakeProbe = startTime;
    int  pidRepliesInSec = 0;
    auto rateWindowStart = startTime;
    double currentPollHz = 0.0;

    // Fast-priority PIDs polled every cycle; secondary PIDs interleaved to keep gauges snappy.
    size_t secondaryCursor = 0;

    while (!m_stop.load() && transport->isOpen()) {
        // 1. Drain any pending on-demand tasks immediately.
        while (!m_stop.load()) {
            QueuedTask task;
            {
                std::lock_guard<std::mutex> lk(m_taskMx);
                if (m_tasks.empty()) break;
                task = std::move(m_tasks.front());
                m_tasks.pop_front();
            }
            runTask(*transport, task, info);
        }

        if (m_stop.load() || !transport->isOpen()) break;

        // If adapter is connected but ECU was asleep (ignition OFF), auto-probe 0100 every 2.5s
        // so turning the ignition ON wakes up live telemetry & DTCs automatically.
        if (!info.ecuResponding) {
            const auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration<double>(now - lastWakeProbe).count() >= 2.5) {
                lastWakeProbe = now;
                std::string rv;
                double volts = 0.0;
                if (transport->exchange("ATRV", rv, 1200) && ObdDecoder::parseBatteryVoltage(rv, volts)) {
                    info.batteryVolts = volts;
                    info.hasBatteryVolts = true;
                }
                querySupportedPids(*transport, info);
                if (info.ecuResponding) {
                    queryVehicleInfo(*transport, info);
                    postState(State::Connected, "Vehicle ECU awake — connected via " + transport->description());
                    queryReadiness(*transport);
                    queryDtcsAndFreezeFrame(*transport);
                } else if (onVehicleInfo) {
                    auto cb = onVehicleInfo;
                    jf::JMainThreadDispatcher::instance().post([cb, info] { cb(info); });
                }
            } else {
                std::unique_lock<std::mutex> lk(m_taskMx);
                m_taskCv.wait_for(lk, std::chrono::milliseconds(150),
                                  [this] { return m_stop.load() || !m_tasks.empty(); });
            }
            continue;
        }

        if (!m_polling.load()) {
            std::unique_lock<std::mutex> lk(m_taskMx);
            m_taskCv.wait_for(lk, std::chrono::milliseconds(100),
                              [this] { return m_stop.load() || !m_tasks.empty() || m_polling.load(); });
            continue;
        }

        if (m_resetMinMax.exchange(false)) {
            for (auto& [k, s] : sampleMap) {
                s.minSeen = s.value;
                s.maxSeen = s.value;
            }
        }

        std::vector<uint8_t> activePids;
        std::vector<uint8_t> priorityPids;
        {
            std::lock_guard<std::mutex> lk(m_pidMx);
            activePids = m_activePids;
            priorityPids = m_priorityPids;
        }

        // Configured priority PIDs (dashboard gauges + charts) polled every sweep, plus 2 rotating secondary PIDs.
        std::vector<uint8_t> sweep;
        std::vector<uint8_t> secondary;
        for (uint8_t pid : activePids) {
            bool isPri = std::find(priorityPids.begin(), priorityPids.end(), pid) != priorityPids.end();
            if (isPri) sweep.push_back(pid);
            else       secondary.push_back(pid);
        }
        for (int k = 0; k < 2 && !secondary.empty(); ++k) {
            sweep.push_back(secondary[secondaryCursor % secondary.size()]);
            ++secondaryCursor;
        }

        for (uint8_t pid : sweep) {
            if (m_stop.load()) break;
            {
                std::lock_guard<std::mutex> lk(m_taskMx);
                if (!m_tasks.empty()) break; // Yield immediately to user command
            }

            std::string reply;
            if (!transport->exchange(formatPidCmd(0x01, pid), reply, 2000)) {
                if (!transport->isOpen()) break;
                continue;
            }

            auto data = ObdDecoder::parseResponseBytes(reply, 0x41, pid);
            double val = 0.0;
            if (ObdDecoder::decodePidValue(pid, data, val)) {
                const double tSec = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - startTime).count();
                const PidDefinition* def = ObdDecoder::findPid(pid);
                auto& s = sampleMap[pid];
                if (!s.valid) {
                    s.pid = pid;
                    s.id   = def ? def->id   : formatPidCmd(0x01, pid);
                    s.name = def ? def->name : s.id;
                    s.unit = def ? def->unit : "";
                    s.minSeen = val;
                    s.maxSeen = val;
                    s.valid = true;
                } else {
                    s.minSeen = std::min(s.minSeen, val);
                    s.maxSeen = std::max(s.maxSeen, val);
                }
                s.value = val;
                s.timestampSec = tSec;
                ++pidRepliesInSec;
            }
        }

        const auto now = std::chrono::steady_clock::now();
        // Periodically refresh adapter voltage (ATRV) every 3s.
        if (std::chrono::duration<double>(now - lastVoltPoll).count() >= 3.0 && transport->isOpen()) {
            lastVoltPoll = now;
            std::string rv;
            double volts = 0.0;
            if (transport->exchange("ATRV", rv, 1200) && ObdDecoder::parseBatteryVoltage(rv, volts)) {
                info.batteryVolts = volts;
                info.hasBatteryVolts = true;
                if (onVehicleInfo) {
                    auto cb = onVehicleInfo;
                    jf::JMainThreadDispatcher::instance().post([cb, info] { cb(info); });
                }
            }
        }

        // Update poll rate Hz.
        double rateDt = std::chrono::duration<double>(now - rateWindowStart).count();
        if (rateDt >= 1.0) {
            currentPollHz = static_cast<double>(pidRepliesInSec) / rateDt;
            pidRepliesInSec = 0;
            rateWindowStart = now;
        }

        // Emit UI snapshot at ~15 Hz max and write CSV row if recording.
        if (std::chrono::duration<double>(now - lastBatchEmit).count() >= 0.065 && !sampleMap.empty()) {
            lastBatchEmit = now;
            const double tSec = std::chrono::duration<double>(now - startTime).count();
            if (m_csv.isRecording()) {
                m_csv.writeRow(tSec, sampleMap);
            }

            std::vector<LiveSample> ordered;
            ordered.reserve(activePids.size());
            for (uint8_t pid : activePids) {
                auto it = sampleMap.find(pid);
                if (it != sampleMap.end() && it->second.valid) {
                    ordered.push_back(it->second);
                }
            }

            if (onLiveBatch && !ordered.empty()) {
                auto cb = onLiveBatch;
                double hz = currentPollHz;
                jf::JMainThreadDispatcher::instance().post([cb, ordered = std::move(ordered), hz] {
                    cb(ordered, hz);
                });
            }
        }
    }

    const bool unexpectedDrop = !m_stop.load();
    const std::string err = transport->lastError();
    transport->close();
    m_csv.stop();
    if (unexpectedDrop) {
        postState(State::Error, err.empty() ? "Connection lost" : err);
    } else {
        postState(State::Disconnected, "Disconnected");
    }
}

} // namespace elm
