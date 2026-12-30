# ELM327 OBD-II Diagnostics (`elm327-diag`)

Native Linux (Vulkan) OBD-II / ELM327 diagnostic suite built on [JFramework](https://github.com/jaytektas/JFramework), with direct Linux Bluetooth Classic (RFCOMM), BLE GATT (BlueZ D-Bus), Serial (`/dev/rfcomm*`, `/dev/ttyUSB*`), a built-in ECU simulator, and automatic GitHub Releases self-updating via `JAppUpdater`.

## Features
- **Live Dashboard**: 6 real-time radial gauges (RPM, Speed, Coolant Temp, Engine Load, Throttle Position, Intake MAP) + live sensor table with Min/Max tracking.
- **Telemetry Charts**: Dual-axis GPU vector strip chart (`JChart`) with selectable PIDs, hover crosshair, scroll-wheel zoom, and configurable time windows.
- **Fault Codes (DTCs) & Freeze Frame**: Read Stored (Mode 03), Pending (Mode 07), and Permanent (Mode 0A) DTCs with SAE J2012 descriptions, Freeze Frame (Mode 02), and Clear DTCs / Reset MIL (Mode 04).
- **Emissions Readiness & ECU Info**: MIL status, Spark/Diesel readiness monitors (Mode 01 PID 01), VIN (Mode 09 02), ECU Name (Mode 09 0A), active protocol (`ATDP`), and battery voltage (`ATRV`).
- **Raw AT / OBD Console**: Direct interactive terminal with quick-command presets.
- **CSV Drive Logging**: Timestamped CSV exports saved to `~/ELM327-logs/`.
- **Auto-Updates**: Checks `jaytektas/elm327-diag` GitHub Releases on startup (or via **Check Updates**), verifies `SHA256SUMS`, and swaps the running AppImage atomically on close.

## Running the AppImage
```bash
chmod +x elm327-diag-*-x86_64.AppImage
./elm327-diag-*-x86_64.AppImage
```
Headless CLI probe (included inside the AppImage):
```bash
./elm327-diag-*-x86_64.AppImage probe --list
./elm327-diag-*-x86_64.AppImage probe 00:1D:A5:68:98:8B
```

## Building from Source
Requires `$HOME/jframework-sdk`, CMake >= 3.20, Ninja, Vulkan, XCB, OpenSSL, and `libsystemd`.
```bash
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$HOME/jframework-sdk
cmake --build build
ctest --test-dir build --output-on-failure
```

## Releasing a New Version
```bash
./tools/release.sh 0.2.0
```
This bumps `CMakeLists.txt`, builds and tests, packages `elm327-diag-0.2.0-x86_64.AppImage` + `SHA256SUMS`, tags `v0.2.0`, pushes to GitHub, and creates the GitHub Release that running AppImages automatically pick up.
