#pragma once

#include <string>

namespace elm {

// SAE J2012 OBD-II Diagnostic Trouble Code dictionary with systematic fallback decoding
// for every valid P/C/B/U code.
class DtcDatabase {
public:
    static std::string lookup(const std::string& code);
};

} // namespace elm
