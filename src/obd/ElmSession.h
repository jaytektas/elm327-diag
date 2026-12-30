#pragma once

#include "CsvLogger.h"
#include "ObdTypes.h"
#include "../transport/IElmTransport.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace elm {

// Manages an ELM327 connection on a dedicated worker thread.
// All UI callbacks are posted to jf::JMainThreadDispatcher so widgets update safely on the UI thread.
class ElmSession {
public:
    enum class State : uint8_t {
        Disconnected,
        Connecting,
        Connected,
        Error
    };

    // UI-thread callbacks (always invoked via JMainThreadDispatcher).
    std::function<void(State, std::string)>                 onStateChanged;
    std::function<void(VehicleInfo)>                        onVehicleInfo;
    std::function<void(std::vector<LiveSample>, double)>    onLiveBatch;   // (samples, pollHz)
    std::function<void(std::vector<DtcCode>, FreezeFrame)>  onDtcReport;
    std::function<void(bool, std::string)>                  onClearResult; // (accepted, humanMessage)
    std::function<void(ReadinessReport)>                    onReadiness;
    std::function<void(std::string, std::string, bool)>     onRawReply;    // (cmd, reply, ok)

    ElmSession() = default;
    ~ElmSession();

    ElmSession(const ElmSession&)            = delete;
    ElmSession& operator=(const ElmSession&) = delete;

    // Takes ownership of the transport and begins async connect + init + polling.
    void connect(std::unique_ptr<IElmTransport> transport);
    void disconnect();

    State state() const { return m_state.load(); }
    bool  isConnected() const { return m_state.load() == State::Connected; }

    void setPollingEnabled(bool enabled) { m_polling.store(enabled); }
    bool isPollingEnabled() const { return m_polling.load(); }

    // Async diagnostic commands queued onto the worker thread.
    void requestDtcAndFreezeFrame();
    void requestClearDtcs();
    void requestReadiness();
    void requestVehicleInfo();
    void sendRawCommand(const std::string& command);

    // CSV drive recording controls.
    bool startCsvLogging(const std::string& directory);
    void stopCsvLogging();
    bool isCsvLogging() const { return m_csv.isRecording(); }
    std::string csvFilePath() const { return m_csv.filePath(); }
    size_t csvRowCount() const { return m_csv.rowCount(); }

    // Reset min/max tracking on live samples.
    void resetMinMax();

    // Sets which PIDs are polled every fast sweep (typically active dashboard gauges + chart PIDs).
    void setPriorityPids(std::vector<uint8_t> pids);

private:
    enum class TaskKind : uint8_t {
        ReadDtcs,
        ClearDtcs,
        ReadReadiness,
        ReadVehicleInfo,
        RawCommand
    };

    struct QueuedTask {
        TaskKind    kind;
        std::string payload;
    };

    void workerLoop(std::unique_ptr<IElmTransport> transport);
    bool initializeElm(IElmTransport& t, VehicleInfo& info);
    void querySupportedPids(IElmTransport& t, VehicleInfo& info);
    void queryVehicleInfo(IElmTransport& t, VehicleInfo& info);
    void queryDtcsAndFreezeFrame(IElmTransport& t);
    void queryReadiness(IElmTransport& t);
    void runTask(IElmTransport& t, const QueuedTask& task, VehicleInfo& info);
    void postState(State s, const std::string& msg);

    std::atomic<State> m_state{State::Disconnected};
    std::atomic<bool>  m_stop{false};
    std::atomic<bool>  m_polling{true};
    std::atomic<bool>  m_resetMinMax{false};

    std::thread             m_worker;
    std::mutex              m_taskMx;
    std::condition_variable m_taskCv;
    std::deque<QueuedTask>  m_tasks;

    std::mutex           m_pidMx;
    std::vector<uint8_t> m_activePids;
    std::vector<uint8_t> m_priorityPids{0x0C, 0x0D, 0x05, 0x04, 0x11, 0x49, 0x0B, 0x23, 0x42};
    CsvLogger            m_csv;
};

} // namespace elm
