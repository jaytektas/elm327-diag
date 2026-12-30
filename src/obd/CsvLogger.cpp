#include "CsvLogger.h"
#include "ObdDecoder.h"

#include <j/core/Log.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iomanip>

namespace elm {

CsvLogger::~CsvLogger() {
    stop();
}

bool CsvLogger::start(const std::string& directory, const std::vector<uint8_t>& pids) {
    std::lock_guard<std::mutex> lk(m_mx);
    if (m_recording) return true;

    std::error_code ec;
    std::filesystem::create_directories(directory, ec);

    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
    localtime_r(&tt, &tmBuf);
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tmBuf);

    m_path = directory + "/obd_log_" + stamp + ".csv";
    m_file.open(m_path, std::ios::out | std::ios::trunc);
    if (!m_file.is_open()) {
        JLOGC("elm.csv", jf::JLogLevel::Error) << "Failed to open CSV log: " << m_path;
        m_path.clear();
        return false;
    }

    m_pids = pids;
    m_rows = 0;
    m_file << "time_s";
    for (uint8_t pid : m_pids) {
        const PidDefinition* def = ObdDecoder::findPid(pid);
        if (def) m_file << "," << def->id << "(" << def->unit << ")";
        else     m_file << ",PID_" << std::hex << static_cast<int>(pid) << std::dec;
    }
    m_file << "\n";
    m_file.flush();
    m_recording = true;
    JLOGC("elm.csv", jf::JLogLevel::Info) << "Started CSV logging to " << m_path;
    return true;
}

void CsvLogger::stop() {
    std::lock_guard<std::mutex> lk(m_mx);
    if (!m_recording) return;
    m_file.flush();
    m_file.close();
    m_recording = false;
    JLOGC("elm.csv", jf::JLogLevel::Info)
        << "Stopped CSV logging (" << m_rows << " rows) -> " << m_path;
}

bool CsvLogger::isRecording() const {
    std::lock_guard<std::mutex> lk(m_mx);
    return m_recording;
}

std::string CsvLogger::filePath() const {
    std::lock_guard<std::mutex> lk(m_mx);
    return m_path;
}

size_t CsvLogger::rowCount() const {
    std::lock_guard<std::mutex> lk(m_mx);
    return m_rows;
}

void CsvLogger::writeRow(double elapsedSec, const std::unordered_map<uint8_t, LiveSample>& samples) {
    std::lock_guard<std::mutex> lk(m_mx);
    if (!m_recording || !m_file.is_open()) return;

    m_file << std::fixed << std::setprecision(3) << elapsedSec;
    for (uint8_t pid : m_pids) {
        m_file << ",";
        auto it = samples.find(pid);
        if (it != samples.end() && it->second.valid) {
            const PidDefinition* def = ObdDecoder::findPid(pid);
            int dec = def ? def->decimals : 2;
            m_file << std::fixed << std::setprecision(dec) << it->second.value;
        }
    }
    m_file << "\n";
    ++m_rows;
    if ((m_rows % 10) == 0) m_file.flush();
}

} // namespace elm
