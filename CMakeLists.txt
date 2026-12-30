cmake_minimum_required(VERSION 3.20)
project(elm327-diag VERSION 0.6.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(JFramework CONFIG REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SYSTEMD REQUIRED libsystemd)

# ---- Core library (transport + OBD-II protocol, zero GUI dependencies) ----
add_library(elm_core STATIC
    src/transport/SerialTransport.cpp
    src/transport/BluetoothDiscovery.cpp
    src/transport/RfcommTransport.cpp
    src/transport/BleTransport.cpp
    src/transport/SimulatorTransport.cpp
    src/obd/DtcDatabase.cpp
    src/obd/ObdDecoder.cpp
    src/obd/AppConfig.cpp
    src/obd/MonitorConfig.cpp
    src/obd/CsvLogger.cpp
    src/obd/ElmSession.cpp
)

target_include_directories(elm_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SYSTEMD_INCLUDE_DIRS}
)

target_link_libraries(elm_core PUBLIC
    JFramework::io
    JFramework::concurrent
    JFramework::platform
    Threads::Threads
    ${SYSTEMD_LIBRARIES}
)

# ---- Native JFramework Desktop Application ----
add_executable(elm327-diag
    src/main.cpp
    src/ui/MainWindow.cpp
)

target_compile_definitions(elm327-diag PRIVATE
    ELM_APP_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(elm327-diag PRIVATE
    elm_core
    JFramework::core
    JFramework::platform
)

# ---- CLI Probe Utility (for headless Bluetooth / ECU testing) ----
add_executable(elm327-probe
    src/probe_main.cpp
)
target_link_libraries(elm327-probe PRIVATE elm_core)

# ---- Unit Tests ----
enable_testing()
add_executable(test_obd
    tests/test_obd.cpp
)
target_link_libraries(test_obd PRIVATE elm_core)
add_test(NAME test_obd COMMAND test_obd)
