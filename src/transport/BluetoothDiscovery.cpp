#include "BluetoothDiscovery.h"

#include <j/core/Log.h>
#include <systemd/sd-bus.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <thread>
#include <unistd.h>

namespace elm {

namespace {

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool containsIcase(const std::string& hay, const std::string& needle) {
    return toLower(hay).find(toLower(needle)) != std::string::npos;
}

void classifyDevice(BluetoothDeviceInfo& d) {
    bool hasSpp = false;
    bool hasBleUart = false;

    for (const auto& u : d.uuids) {
        const std::string lu = toLower(u);
        if (lu.rfind("00001101-", 0) == 0) hasSpp = true;
        if (lu.rfind("0000fff0-", 0) == 0 ||
            lu.rfind("0000ffe0-", 0) == 0 ||
            lu.rfind("000018f0-", 0) == 0 ||
            lu.rfind("6e400001-", 0) == 0) {
            hasBleUart = true;
        }
    }

    if (hasSpp && hasBleUart) d.kind = BtTransportKind::Dual;
    else if (hasSpp)          d.kind = BtTransportKind::ClassicSpp;
    else if (hasBleUart)      d.kind = BtTransportKind::Ble;
    else                      d.kind = BtTransportKind::Unknown;

    d.looksLikeObd = hasSpp || hasBleUart ||
        containsIcase(d.name, "obd") ||
        containsIcase(d.name, "elm") ||
        containsIcase(d.name, "vlink") ||
        containsIcase(d.name, "v-link") ||
        containsIcase(d.name, "vgate") ||
        containsIcase(d.name, "icar") ||
        containsIcase(d.name, "konnwei") ||
        containsIcase(d.name, "carista") ||
        containsIcase(d.name, "veepeak") ||
        containsIcase(d.name, "bafx") ||
        containsIcase(d.name, "scan");
}

bool findDefaultAdapter(sd_bus* bus, std::string& adapterPath) {
    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    int r = sd_bus_call_method(bus, "org.bluez", "/",
                               "org.freedesktop.DBus.ObjectManager",
                               "GetManagedObjects", &err, &reply, "");
    if (r < 0) {
        sd_bus_error_free(&err);
        return false;
    }

    r = sd_bus_message_enter_container(reply, 'a', "{oa{sa{sv}}}");
    while (r > 0 && sd_bus_message_enter_container(reply, 'e', "oa{sa{sv}}") > 0) {
        const char* objPath = nullptr;
        sd_bus_message_read(reply, "o", &objPath);
        sd_bus_message_enter_container(reply, 'a', "{sa{sv}}");
        while (sd_bus_message_enter_container(reply, 'e', "sa{sv}") > 0) {
            const char* iface = nullptr;
            sd_bus_message_read(reply, "s", &iface);
            sd_bus_message_skip(reply, "a{sv}");
            sd_bus_message_exit_container(reply);
            if (iface && std::strcmp(iface, "org.bluez.Adapter1") == 0 && adapterPath.empty()) {
                adapterPath = objPath ? objPath : "";
            }
        }
        sd_bus_message_exit_container(reply);
        sd_bus_message_exit_container(reply);
    }
    sd_bus_message_exit_container(reply);
    sd_bus_message_unref(reply);
    sd_bus_error_free(&err);
    return !adapterPath.empty();
}

} // namespace

std::string BluetoothDiscovery::deviceObjectPath(const std::string& address,
                                                 const std::string& adapter) {
    std::string mac = address;
    for (char& c : mac) {
        if (c == ':' || c == '-') c = '_';
        else c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return "/org/bluez/" + adapter + "/dev_" + mac;
}

std::vector<BluetoothDeviceInfo> BluetoothDiscovery::listDevices(std::string* errorOut) {
    std::vector<BluetoothDeviceInfo> out;
    sd_bus* bus = nullptr;
    int r = sd_bus_open_system(&bus);
    if (r < 0) {
        if (errorOut) *errorOut = std::string("Cannot open system D-Bus: ") + std::strerror(-r);
        JLOGC("elm.bt", jf::JLogLevel::Warn) << "sd_bus_open_system failed: " << std::strerror(-r);
        return out;
    }

    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message* reply = nullptr;
    r = sd_bus_call_method(bus, "org.bluez", "/",
                           "org.freedesktop.DBus.ObjectManager",
                           "GetManagedObjects", &err, &reply, "");
    if (r < 0) {
        if (errorOut) *errorOut = err.message ? err.message : std::strerror(-r);
        JLOGC("elm.bt", jf::JLogLevel::Warn) << "BlueZ GetManagedObjects failed: "
                                             << (err.message ? err.message : std::strerror(-r));
        sd_bus_error_free(&err);
        sd_bus_unref(bus);
        return out;
    }

    r = sd_bus_message_enter_container(reply, 'a', "{oa{sa{sv}}}");
    while (r > 0 && sd_bus_message_enter_container(reply, 'e', "oa{sa{sv}}") > 0) {
        const char* objPath = nullptr;
        sd_bus_message_read(reply, "o", &objPath);
        sd_bus_message_enter_container(reply, 'a', "{sa{sv}}");

        while (sd_bus_message_enter_container(reply, 'e', "sa{sv}") > 0) {
            const char* iface = nullptr;
            sd_bus_message_read(reply, "s", &iface);

            if (iface && std::strcmp(iface, "org.bluez.Device1") == 0) {
                BluetoothDeviceInfo dev;
                dev.objectPath = objPath ? objPath : "";

                sd_bus_message_enter_container(reply, 'a', "{sv}");
                while (sd_bus_message_enter_container(reply, 'e', "sv") > 0) {
                    const char* prop = nullptr;
                    sd_bus_message_read(reply, "s", &prop);
                    if (!prop) {
                        sd_bus_message_skip(reply, "v");
                        sd_bus_message_exit_container(reply);
                        continue;
                    }

                    if (std::strcmp(prop, "Address") == 0) {
                        const char* val = nullptr;
                        if (sd_bus_message_read(reply, "v", "s", &val) >= 0 && val)
                            dev.address = val;
                    } else if (std::strcmp(prop, "Alias") == 0 || std::strcmp(prop, "Name") == 0) {
                        const char* val = nullptr;
                        if (sd_bus_message_read(reply, "v", "s", &val) >= 0 && val) {
                            if (std::strcmp(prop, "Name") == 0 || dev.name.empty())
                                dev.name = val;
                        }
                    } else if (std::strcmp(prop, "Paired") == 0) {
                        int v = 0;
                        if (sd_bus_message_read(reply, "v", "b", &v) >= 0) dev.paired = (v != 0);
                    } else if (std::strcmp(prop, "Trusted") == 0) {
                        int v = 0;
                        if (sd_bus_message_read(reply, "v", "b", &v) >= 0) dev.trusted = (v != 0);
                    } else if (std::strcmp(prop, "Connected") == 0) {
                        int v = 0;
                        if (sd_bus_message_read(reply, "v", "b", &v) >= 0) dev.connected = (v != 0);
                    } else if (std::strcmp(prop, "RSSI") == 0) {
                        int16_t v = 0;
                        if (sd_bus_message_read(reply, "v", "n", &v) >= 0) {
                            dev.rssi = v;
                            dev.hasRssi = true;
                        }
                    } else if (std::strcmp(prop, "UUIDs") == 0) {
                        if (sd_bus_message_enter_container(reply, 'v', "as") > 0) {
                            if (sd_bus_message_enter_container(reply, 'a', "s") > 0) {
                                const char* u = nullptr;
                                while (sd_bus_message_read(reply, "s", &u) > 0) {
                                    if (u) dev.uuids.emplace_back(u);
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

                if (!dev.address.empty()) {
                    if (dev.name.empty()) dev.name = dev.address;
                    classifyDevice(dev);
                    // Filter out anonymous BLE beacons whose "name" is just their MAC with dashes
                    // unless they are paired or expose an OBD/SPP service.
                    std::string dashMac = dev.address;
                    std::replace(dashMac.begin(), dashMac.end(), ':', '-');
                    bool unnamedBeacon = (dev.name == dev.address || dev.name == dashMac);
                    if (dev.paired || dev.looksLikeObd || !unnamedBeacon) {
                        out.push_back(std::move(dev));
                    }
                }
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
    sd_bus_unref(bus);

    // Sort OBD-looking and paired devices first so ELM327 dongles appear at the top.
    std::sort(out.begin(), out.end(), [](const BluetoothDeviceInfo& a, const BluetoothDeviceInfo& b) {
        if (a.looksLikeObd != b.looksLikeObd) return a.looksLikeObd > b.looksLikeObd;
        if (a.paired != b.paired)             return a.paired > b.paired;
        return a.name < b.name;
    });
    return out;
}

std::vector<BluetoothDeviceInfo> BluetoothDiscovery::scan(int durationMs, std::string* errorOut) {
    sd_bus* bus = nullptr;
    int r = sd_bus_open_system(&bus);
    if (r < 0) {
        if (errorOut) *errorOut = std::string("Cannot open system D-Bus: ") + std::strerror(-r);
        return {};
    }

    std::string adapter;
    if (!findDefaultAdapter(bus, adapter)) {
        if (errorOut) *errorOut = "No Bluetooth adapter found via BlueZ";
        sd_bus_unref(bus);
        return {};
    }

    sd_bus_error err = SD_BUS_ERROR_NULL;
    r = sd_bus_call_method(bus, "org.bluez", adapter.c_str(),
                           "org.bluez.Adapter1", "StartDiscovery", &err, nullptr, "");
    bool startedHere = (r >= 0);
    if (r < 0) {
        // "InProgress" is benign if another app is already scanning.
        if (!err.name || std::strcmp(err.name, "org.bluez.Error.InProgress") != 0) {
            JLOGC("elm.bt", jf::JLogLevel::Warn) << "StartDiscovery: "
                                                 << (err.message ? err.message : std::strerror(-r));
        }
    }
    sd_bus_error_free(&err);

    std::this_thread::sleep_for(std::chrono::milliseconds(std::clamp(durationMs, 1000, 15000)));

    if (startedHere) {
        sd_bus_error stopErr = SD_BUS_ERROR_NULL;
        sd_bus_call_method(bus, "org.bluez", adapter.c_str(),
                           "org.bluez.Adapter1", "StopDiscovery", &stopErr, nullptr, "");
        sd_bus_error_free(&stopErr);
    }

    sd_bus_unref(bus);
    return listDevices(errorOut);
}

std::vector<std::string> BluetoothDiscovery::listSerialNodes() {
    std::vector<std::string> nodes;
    DIR* dir = opendir("/dev");
    if (!dir) return nodes;

    while (struct dirent* ent = readdir(dir)) {
        std::string name = ent->d_name;
        if (name.rfind("rfcomm", 0) == 0 ||
            name.rfind("ttyUSB", 0) == 0 ||
            name.rfind("ttyACM", 0) == 0) {
            std::string path = "/dev/" + name;
            if (access(path.c_str(), F_OK) == 0)
                nodes.push_back(std::move(path));
        }
    }
    closedir(dir);
    std::sort(nodes.begin(), nodes.end());
    return nodes;
}

} // namespace elm
