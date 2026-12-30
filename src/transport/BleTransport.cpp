#include "BleTransport.h"
#include "BluetoothDiscovery.h"

#include <j/core/Log.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <thread>

namespace elm {

namespace {

std::string lowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

int onPropertiesChanged(sd_bus_message* m, void* userdata, sd_bus_error*) {
    auto* self = static_cast<BleTransport*>(userdata);
    const char* iface = nullptr;
    if (sd_bus_message_read(m, "s", &iface) < 0 || !iface) return 0;
    if (std::strcmp(iface, "org.bluez.GattCharacteristic1") != 0) return 0;

    if (sd_bus_message_enter_container(m, 'a', "{sv}") > 0) {
        while (sd_bus_message_enter_container(m, 'e', "sv") > 0) {
            const char* prop = nullptr;
            sd_bus_message_read(m, "s", &prop);
            if (prop && std::strcmp(prop, "Value") == 0) {
                if (sd_bus_message_enter_container(m, 'v', "ay") > 0) {
                    const void* ptr = nullptr;
                    size_t len = 0;
                    if (sd_bus_message_read_array(m, 'y', &ptr, &len) >= 0 && ptr && len > 0) {
                        self->onNotifyBytes(static_cast<const uint8_t*>(ptr), len);
                    }
                    sd_bus_message_exit_container(m);
                }
            } else {
                sd_bus_message_skip(m, "v");
            }
            sd_bus_message_exit_container(m);
        }
        sd_bus_message_exit_container(m);
    }
    return 0;
}

} // namespace

BleTransport::BleTransport(std::string macAddress, std::string devicePath)
    : m_mac(std::move(macAddress)),
      m_devicePath(devicePath.empty() ? BluetoothDiscovery::deviceObjectPath(m_mac) : std::move(devicePath)) {}

BleTransport::~BleTransport() {
    close();
}

void BleTransport::onNotifyBytes(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        if (data[i] != 0) m_rxAccum.push_back(static_cast<char>(data[i]));
    }
}

bool BleTransport::discoverCharacteristics() {
    m_writeCharPath.clear();
    m_notifyCharPath.clear();

    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    int r = sd_bus_call_method(m_bus, "org.bluez", "/",
                               "org.freedesktop.DBus.ObjectManager",
                               "GetManagedObjects", &err, &reply, "");
    if (r < 0) {
        m_lastError = err.message ? err.message : std::strerror(-r);
        sd_bus_error_free(&err);
        return false;
    }

    struct CharInfo {
        std::string path;
        std::string uuid;
        bool canWrite{false};
        bool canNotify{false};
    };
    std::vector<CharInfo> chars;

    r = sd_bus_message_enter_container(reply, 'a', "{oa{sa{sv}}}");
    while (r > 0 && sd_bus_message_enter_container(reply, 'e', "oa{sa{sv}}") > 0) {
        const char* objPath = nullptr;
        sd_bus_message_read(reply, "o", &objPath);
        std::string pathStr = objPath ? objPath : "";
        bool belongsToDev = (pathStr.rfind(m_devicePath + "/", 0) == 0);

        sd_bus_message_enter_container(reply, 'a', "{sa{sv}}");
        while (sd_bus_message_enter_container(reply, 'e', "sa{sv}") > 0) {
            const char* iface = nullptr;
            sd_bus_message_read(reply, "s", &iface);
            if (belongsToDev && iface && std::strcmp(iface, "org.bluez.GattCharacteristic1") == 0) {
                CharInfo ci;
                ci.path = pathStr;
                sd_bus_message_enter_container(reply, 'a', "{sv}");
                while (sd_bus_message_enter_container(reply, 'e', "sv") > 0) {
                    const char* prop = nullptr;
                    sd_bus_message_read(reply, "s", &prop);
                    if (prop && std::strcmp(prop, "UUID") == 0) {
                        const char* u = nullptr;
                        if (sd_bus_message_read(reply, "v", "s", &u) >= 0 && u)
                            ci.uuid = lowerStr(u);
                    } else if (prop && std::strcmp(prop, "Flags") == 0) {
                        if (sd_bus_message_enter_container(reply, 'v', "as") > 0) {
                            if (sd_bus_message_enter_container(reply, 'a', "s") > 0) {
                                const char* fl = nullptr;
                                while (sd_bus_message_read(reply, "s", &fl) > 0 && fl) {
                                    if (std::strcmp(fl, "write") == 0 ||
                                        std::strcmp(fl, "write-without-response") == 0)
                                        ci.canWrite = true;
                                    if (std::strcmp(fl, "notify") == 0 ||
                                        std::strcmp(fl, "indicate") == 0)
                                        ci.canNotify = true;
                                }
                                sd_bus_message_exit_container(reply);
                            }
                            sd_bus_message_exit_container(reply);
                        }
                    } else {
                        sd_bus_message_skip(reply, "v");
                    }
                    sd_bus_message_exit_container(reply);
                }
                sd_bus_message_exit_container(reply);
                chars.push_back(std::move(ci));
            } else {
                sd_bus_message_skip(reply, "a{sv}");
            }
            sd_bus_message_exit_container(reply);
        }
        sd_bus_message_exit_container(reply);
        sd_bus_message_exit_container(reply);
    }
    sd_bus_message_exit_container(reply);
    sd_bus_message_unref(reply);
    sd_bus_error_free(&err);

    // Match well-known ELM327 BLE UUID pairs first.
    auto findUuid = [&](const char* prefix) -> const CharInfo* {
        for (const auto& c : chars)
            if (c.uuid.rfind(prefix, 0) == 0) return &c;
        return nullptr;
    };

    if (auto* n = findUuid("0000fff1-")) m_notifyCharPath = n->path;
    if (auto* w = findUuid("0000fff2-")) m_writeCharPath  = w->path;
    if (m_notifyCharPath.empty() || m_writeCharPath.empty()) {
        if (auto* n = findUuid("00002af0-")) m_notifyCharPath = n->path;
        if (auto* w = findUuid("00002af1-")) m_writeCharPath  = w->path;
    }
    if (m_notifyCharPath.empty() || m_writeCharPath.empty()) {
        if (auto* rw = findUuid("0000ffe1-")) {
            m_notifyCharPath = rw->path;
            m_writeCharPath  = rw->path;
        }
    }
    if (m_notifyCharPath.empty() || m_writeCharPath.empty()) {
        if (auto* n = findUuid("6e400003-")) m_notifyCharPath = n->path;
        if (auto* w = findUuid("6e400002-")) m_writeCharPath  = w->path;
    }

    // Generic fallback: first notify + first write characteristic on the device.
    if (m_notifyCharPath.empty()) {
        for (const auto& c : chars) if (c.canNotify) { m_notifyCharPath = c.path; break; }
    }
    if (m_writeCharPath.empty()) {
        for (const auto& c : chars) if (c.canWrite) { m_writeCharPath = c.path; break; }
    }

    if (m_writeCharPath.empty() || m_notifyCharPath.empty()) {
        m_lastError = "No compatible BLE UART GATT characteristics found on " + m_mac;
        return false;
    }
    return true;
}

bool BleTransport::open() {
    close();
    m_lastError.clear();
    m_rxAccum.clear();

    int r = sd_bus_open_system(&m_bus);
    if (r < 0) {
        m_lastError = std::string("Cannot open system D-Bus: ") + std::strerror(-r);
        return false;
    }

    // Connect device via BlueZ Device1.Connect()
    sd_bus_error err = SD_BUS_ERROR_NULL;
    r = sd_bus_call_method(m_bus, "org.bluez", m_devicePath.c_str(),
                           "org.bluez.Device1", "Connect", &err, nullptr, "");
    if (r < 0) {
        m_lastError = std::string("BLE Connect failed: ") +
                      (err.message ? err.message : std::strerror(-r));
        sd_bus_error_free(&err);
        close();
        return false;
    }
    sd_bus_error_free(&err);

    // Wait briefly for BlueZ ServicesResolved to finish populating GATT objects.
    for (int attempt = 0; attempt < 25; ++attempt) {
        int resolved = 0;
        sd_bus_error perr = SD_BUS_ERROR_NULL;
        if (sd_bus_get_property_trivial(m_bus, "org.bluez", m_devicePath.c_str(),
                                        "org.bluez.Device1", "ServicesResolved",
                                        &perr, 'b', &resolved) >= 0 && resolved) {
            sd_bus_error_free(&perr);
            break;
        }
        sd_bus_error_free(&perr);
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }

    if (!discoverCharacteristics()) {
        close();
        return false;
    }

    std::string match = "type='signal',sender='org.bluez',interface='org.freedesktop.DBus.Properties',"
                        "member='PropertiesChanged',path='" + m_notifyCharPath + "'";
    r = sd_bus_add_match(m_bus, &m_notifySlot, match.c_str(), onPropertiesChanged, this);
    if (r < 0) {
        m_lastError = std::string("sd_bus_add_match failed: ") + std::strerror(-r);
        close();
        return false;
    }

    r = sd_bus_call_method(m_bus, "org.bluez", m_notifyCharPath.c_str(),
                           "org.bluez.GattCharacteristic1", "StartNotify", &err, nullptr, "");
    if (r < 0) {
        m_lastError = std::string("BLE StartNotify failed: ") +
                      (err.message ? err.message : std::strerror(-r));
        sd_bus_error_free(&err);
        close();
        return false;
    }
    sd_bus_error_free(&err);

    m_open = true;
    JLOGC("elm.ble", jf::JLogLevel::Info)
        << "Connected BLE GATT " << m_mac << " (TX=" << m_writeCharPath
        << ", RX=" << m_notifyCharPath << ")";
    return true;
}

void BleTransport::close() {
    m_open = false;
    if (m_bus) {
        if (!m_notifyCharPath.empty()) {
            sd_bus_error err = SD_BUS_ERROR_NULL;
            sd_bus_call_method(m_bus, "org.bluez", m_notifyCharPath.c_str(),
                               "org.bluez.GattCharacteristic1", "StopNotify", &err, nullptr, "");
            sd_bus_error_free(&err);
        }
        if (m_notifySlot) {
            sd_bus_slot_unref(m_notifySlot);
            m_notifySlot = nullptr;
        }
        sd_bus_unref(m_bus);
        m_bus = nullptr;
    }
}

bool BleTransport::isOpen() const {
    return m_open;
}

bool BleTransport::exchange(const std::string& command, std::string& response, int timeoutMs) {
    response.clear();
    if (!m_open || !m_bus) {
        m_lastError = "BLE GATT transport is not connected";
        return false;
    }

    m_rxAccum.clear();
    std::string wire = command + "\r";

    // Write in 20-byte BLE MTU chunks for broad compatibility with cheap adapters.
    for (size_t off = 0; off < wire.size(); off += 20) {
        size_t chunkLen = std::min<size_t>(20, wire.size() - off);
        sd_bus_message* msg = nullptr;
        int r = sd_bus_message_new_method_call(m_bus, &msg, "org.bluez", m_writeCharPath.c_str(),
                                               "org.bluez.GattCharacteristic1", "WriteValue");
        if (r < 0) { m_lastError = "Failed to build BLE WriteValue call"; return false; }

        sd_bus_message_append_array(msg, 'y', wire.data() + off, chunkLen);
        sd_bus_message_open_container(msg, 'a', "{sv}");
        sd_bus_message_close_container(msg);

        sd_bus_error err = SD_BUS_ERROR_NULL;
        r = sd_bus_call(m_bus, msg, 3000000, &err, nullptr);
        sd_bus_message_unref(msg);
        if (r < 0) {
            m_lastError = std::string("BLE WriteValue failed: ") +
                          (err.message ? err.message : std::strerror(-r));
            sd_bus_error_free(&err);
            return false;
        }
        sd_bus_error_free(&err);
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        while (sd_bus_process(m_bus, nullptr) > 0) {}

        size_t pos = m_rxAccum.find('>');
        if (pos != std::string::npos) {
            response = m_rxAccum.substr(0, pos);
            m_rxAccum.erase(0, pos + 1);
            return true;
        }

        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            m_lastError = "Timeout waiting for BLE ELM327 prompt ('>')";
            return false;
        }
        uint64_t waitUs = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(deadline - now).count());
        sd_bus_wait(m_bus, std::min<uint64_t>(waitUs, 100000));
    }
}

std::string BleTransport::description() const {
    return "BLE GATT (" + m_mac + ")";
}

std::string BleTransport::lastError() const {
    return m_lastError;
}

} // namespace elm
