#pragma once

#include "ObdTypes.h"
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace elm {

// Thread-safe CSV drive telemetry logger. Writes timestamped rows containing all active PIDs.
class CsvLogger {
public:
    CsvLogger() = default;
    ~CsvLogger();

    bool start(const std::string& directory, const std::vector<uint8_t>& pids);
    void stop();
    bool isRecording() const;
    std::string filePath() const;
    size_t rowCount() const;

    // Appends one row snapshot of the latest values.
    void writeRow(double elapsedSec, const std::unordered_map<uint8_t, LiveSample>& samples);

private:
    mutable std::mutex   m_mx;
    std::ofstream        m_file;
    std::string          m_path;
    std::vector<uint8_t> m_pids;
    bool                 m_recording{false};
    size_t               m_rows{0};
};

} // namespace elm
