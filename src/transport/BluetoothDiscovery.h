#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace elm {

enum class BtTransportKind : uint8_t {
    ClassicSpp,
    Ble,
    Dual,
    Unknown
};

struct BluetoothDeviceInfo {
    std::string     address;        // "AA:BB:CC:DD:EE:FF"
    std::string     name;           // "OBDII", "V-LINK", etc.
    std::string     objectPath;     // "/org/bluez/hci0/dev_AA_BB_..."
    bool            paired{false};
    bool            trusted{false};
    bool            connected{false};
    int16_t         rssi{0};
    bool            hasRssi{false};
    BtTransportKind kind{BtTransportKind::Unknown};
    bool            looksLikeObd{false};
    std::vector<std::string> uuids;
};

// Queries Linux BlueZ over system D-Bus (sd-bus) to enumerate known/paired Bluetooth devices
// and optionally run a timed discovery scan. Zero shell-outs or hardcoded paths.
class BluetoothDiscovery {
public:
    // Lists all Bluetooth devices currently known to BlueZ (paired + recently discovered).
    static std::vector<BluetoothDeviceInfo> listDevices(std::string* errorOut = nullptr);

    // Starts BlueZ discovery on the default adapter for `durationMs` milliseconds, then stops
    // discovery and returns the updated device list. Blocking — call from a worker thread.
    static std::vector<BluetoothDeviceInfo> scan(int durationMs = 5000,
                                                 std::string* errorOut = nullptr);

    // Converts a MAC address ("AA:BB:CC:DD:EE:FF") and optional adapter ("hci0") to BlueZ path.
    static std::string deviceObjectPath(const std::string& address,
                                        const std::string& adapter = "hci0");

    // Lists Linux serial & rfcomm device nodes (/dev/rfcomm*, /dev/ttyUSB*, /dev/ttyACM*).
    static std::vector<std::string> listSerialNodes();
};

} // namespace elm
