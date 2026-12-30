#include "obd/ObdDecoder.h"
#include "transport/BluetoothDiscovery.h"
#include "transport/RfcommTransport.h"

#include <j/core/Log.h>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    jf::JLog::instance().setGlobalLevel(jf::JLogLevel::Info);

    if (argc < 2 || std::string(argv[1]) == "--list") {
        std::string err;
        auto devs = elm::BluetoothDiscovery::listDevices(&err);
        if (!err.empty()) std::cerr << "BlueZ note: " << err << "\n";
        std::cout << "Found " << devs.size() << " Bluetooth device(s):\n";
        for (const auto& d : devs) {
            std::cout << "  " << d.address << "  " << d.name
                      << (d.paired ? " [Paired]" : "")
                      << (d.looksLikeObd ? " [OBD]" : "") << "\n";
        }
        return 0;
    }

    std::string mac = argv[1];
    elm::RfcommTransport t(mac, 1);
    if (!t.open()) {
        std::cerr << "OPEN FAILED: " << t.lastError() << "\n";
        return 1;
    }
    std::cout << "Connected: " << t.description() << "\n";

    auto ask = [&](const std::string& cmd, int timeoutMs = 4000) {
        std::string rep;
        bool ok = t.exchange(cmd, rep, timeoutMs);
        std::cout << ">> " << cmd << "\n";
        if (!ok) {
            std::cout << "!! FAIL: " << t.lastError() << " (partial: " << elm::ObdDecoder::cleanAtReply(rep) << ")\n";
        } else {
            std::cout << "<< " << elm::ObdDecoder::cleanAtReply(rep) << "\n";
        }
        return rep;
    };

    ask("ATZ", 5000);
    ask("ATE0", 2000);
    ask("ATL0", 2000);
    ask("ATS0", 2000);
    ask("ATH0", 2000);
    ask("ATSP0", 3000);
    ask("ATI", 2000);
    ask("ATRV", 2000);
    ask("0100", 8000);
    ask("ATDP", 2000);
    ask("0101", 4000);
    ask("03", 5000);
    ask("0902", 5000);

    for (int i = 2; i < argc; ++i) {
        ask(argv[i], 5000);
    }

    t.close();
    return 0;
}
