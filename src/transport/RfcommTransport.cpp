#include "RfcommTransport.h"

#include <j/core/Log.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace elm {

namespace {

// Linux kernel Bluetooth RFCOMM socket ABI (<bluetooth/bluetooth.h> + <bluetooth/rfcomm.h>)
// Defined directly so libbluetooth-dev is not required to compile on Ubuntu.
constexpr int kAfBluetooth  = 31;
constexpr int kBtProtoRfcomm = 3;

struct BdAddr {
    uint8_t b[6];
};

struct SockAddrRc {
    sa_family_t rc_family;
    BdAddr      rc_bdaddr;
    uint8_t     rc_channel;
};

std::string explainBtErrno(int errNum, const std::string& mac) {
    switch (errNum) {
        case EHOSTDOWN:
        case EHOSTUNREACH:
            return "ELM327 (" + mac + ") is out of range or powered off — check that the dongle is plugged into the OBD-II port and move closer.";
        case ECONNREFUSED:
            return "Bluetooth connection refused by " + mac + " — make sure no other app is connected and the adapter is paired (PIN 1234 or 0000).";
        case ETIMEDOUT:
            return "Timed out reaching " + mac + " — adapter may be out of Bluetooth range or asleep.";
        case EACCES:
        case EPERM:
            return "Bluetooth permission or pairing required for " + mac + " — pair & trust the adapter first (PIN 1234 or 0000).";
        case ENETDOWN:
            return "Local Bluetooth adapter is powered off — enable Bluetooth in system settings.";
        default:
            return "Bluetooth RFCOMM error (" + std::string(std::strerror(errNum)) + ") connecting to " + mac;
    }
}

bool parseMacAddress(const std::string& mac, BdAddr& out) {
    unsigned int b[6] = {};
    if (std::sscanf(mac.c_str(), "%2x:%2x:%2x:%2x:%2x:%2x",
                    &b[5], &b[4], &b[3], &b[2], &b[1], &b[0]) != 6) {
        return false;
    }
    for (int i = 0; i < 6; ++i) out.b[i] = static_cast<uint8_t>(b[i]);
    return true;
}

} // namespace

RfcommTransport::RfcommTransport(std::string macAddress, uint8_t channel)
    : m_mac(std::move(macAddress)), m_channel(channel) {}

RfcommTransport::~RfcommTransport() {
    close();
}

bool RfcommTransport::tryConnectChannel(uint8_t ch, int timeoutMs) {
    BdAddr addr{};
    if (!parseMacAddress(m_mac, addr)) {
        m_lastError = "Invalid Bluetooth MAC address: " + m_mac;
        return false;
    }

    int fd = ::socket(kAfBluetooth, SOCK_STREAM | SOCK_CLOEXEC, kBtProtoRfcomm);
    if (fd < 0) {
        m_lastError = std::string("RFCOMM socket() failed: ") + std::strerror(errno);
        return false;
    }

    int flags = ::fcntl(fd, F_GETFL, 0);
    ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    SockAddrRc sa{};
    sa.rc_family  = kAfBluetooth;
    sa.rc_bdaddr  = addr;
    sa.rc_channel = ch;

    int rc = ::connect(fd, reinterpret_cast<struct sockaddr*>(&sa), sizeof(sa));
    if (rc < 0 && errno != EINPROGRESS) {
        m_lastError = explainBtErrno(errno, m_mac);
        ::close(fd);
        return false;
    }

    if (rc < 0) {
        struct pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLOUT;
        int pr = ::poll(&pfd, 1, timeoutMs);
        if (pr <= 0) {
            m_lastError = (pr == 0)
                ? explainBtErrno(ETIMEDOUT, m_mac)
                : explainBtErrno(errno, m_mac);
            ::close(fd);
            return false;
        }
        int soErr = 0;
        socklen_t len = sizeof(soErr);
        ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &soErr, &len);
        if (soErr != 0) {
            m_lastError = explainBtErrno(soErr, m_mac);
            ::close(fd);
            return false;
        }
    }

    m_fd = fd;
    m_channel = ch;
    return true;
}

bool RfcommTransport::open() {
    close();
    m_lastError.clear();

    // Almost all ELM327 Classic SPP adapters listen on RFCOMM channel 1; fall back to 2..4 if needed.
    const uint8_t channels[] = { m_channel, 1, 2, 3, 4 };
    for (size_t i = 0; i < sizeof(channels); ++i) {
        const uint8_t ch = channels[i];
        bool alreadyTried = false;
        for (size_t j = 0; j < i; ++j) {
            if (channels[j] == ch) { alreadyTried = true; break; }
        }
        if (alreadyTried || ch == 0) continue;

        JLOGC("elm.rfcomm", jf::JLogLevel::Info)
            << "Connecting RFCOMM to " << m_mac << " channel " << static_cast<int>(ch);
        if (tryConnectChannel(ch, 5000)) {
            JLOGC("elm.rfcomm", jf::JLogLevel::Info)
                << "Connected RFCOMM to " << m_mac << " on channel " << static_cast<int>(ch);
            // Drain any stale welcome bytes.
            char junk[256];
            struct pollfd pfd{ m_fd, POLLIN, 0 };
            while (::poll(&pfd, 1, 50) > 0) {
                if (::read(m_fd, junk, sizeof(junk)) <= 0) break;
            }
            return true;
        }
    }
    JLOGC("elm.rfcomm", jf::JLogLevel::Error) << m_lastError;
    return false;
}

void RfcommTransport::close() {
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

bool RfcommTransport::isOpen() const {
    return m_fd >= 0;
}

bool RfcommTransport::exchange(const std::string& command, std::string& response, int timeoutMs) {
    response.clear();
    if (m_fd < 0) {
        m_lastError = "RFCOMM socket is not connected";
        return false;
    }

    const std::string wire = command + "\r";
    size_t sent = 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);

    while (sent < wire.size()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            m_lastError = "RFCOMM write timeout";
            return false;
        }
        const int remMs = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        struct pollfd pfd{ m_fd, POLLOUT, 0 };
        int pr = ::poll(&pfd, 1, std::max(1, remMs));
        if (pr <= 0) {
            m_lastError = "RFCOMM write poll failed";
            return false;
        }
        ssize_t n = ::write(m_fd, wire.data() + sent, wire.size() - sent);
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) continue;
            m_lastError = std::string("RFCOMM write error: ") + std::strerror(errno);
            close();
            return false;
        }
        sent += static_cast<size_t>(n);
    }

    char buf[512];
    while (true) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            m_lastError = "Timeout waiting for ELM327 prompt ('>')";
            return false;
        }
        const int remMs = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        struct pollfd pfd{ m_fd, POLLIN, 0 };
        int pr = ::poll(&pfd, 1, std::max(1, std::min(remMs, 200)));
        if (pr == 0) continue;
        if (pr < 0) {
            if (errno == EINTR) continue;
            m_lastError = std::string("RFCOMM read poll error: ") + std::strerror(errno);
            close();
            return false;
        }
        if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) {
            m_lastError = "Bluetooth RFCOMM link disconnected";
            close();
            return false;
        }
        ssize_t n = ::read(m_fd, buf, sizeof(buf));
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) continue;
            m_lastError = std::string("RFCOMM read error: ") + std::strerror(errno);
            close();
            return false;
        }
        if (n == 0) {
            m_lastError = "Bluetooth RFCOMM peer closed connection";
            close();
            return false;
        }
        for (ssize_t i = 0; i < n; ++i) {
            char c = buf[i];
            if (c == '\0') continue;
            if (c == '>') return true;
            response.push_back(c);
        }
    }
}

std::string RfcommTransport::description() const {
    return "BT Classic (" + m_mac + " ch " + std::to_string(m_channel) + ")";
}

std::string RfcommTransport::lastError() const {
    return m_lastError;
}

} // namespace elm
