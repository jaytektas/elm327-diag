#include "DtcDatabase.h"

#include <unordered_map>

namespace elm {

std::string DtcDatabase::lookup(const std::string& code) {
    static const std::unordered_map<std::string, const char*> kKnown = {
        // Fuel Rail / Common Rail / Metering (P00xx)
        {"P0001", "Fuel Volume Regulator Control Circuit / Open"},
        {"P0002", "Fuel Volume Regulator Control Circuit Range/Performance"},
        {"P0003", "Fuel Volume Regulator Control Circuit Low"},
        {"P0004", "Fuel Volume Regulator Control Circuit High"},
        {"P0016", "Crankshaft Position - Camshaft Position Correlation (Bank 1 Sensor A)"},
        {"P0087", "Fuel Rail/System Pressure - Too Low"},
        {"P0088", "Fuel Rail/System Pressure - Too High"},
        {"P0089", "Fuel Pressure Regulator 1 Performance"},
        {"P0090", "Fuel Pressure Regulator 1 Control Circuit"},
        {"P0093", "Fuel System Leak Detected - Large Leak"},
        {"P0094", "Fuel System Leak Detected - Small Leak"},

        // Fuel & Air Metering
        {"P0100", "Mass or Volume Air Flow (MAF) Circuit Malfunction"},
        {"P0101", "Mass or Volume Air Flow (MAF) Circuit Range/Performance"},
        {"P0102", "Mass or Volume Air Flow (MAF) Circuit Low Input"},
        {"P0103", "Mass or Volume Air Flow (MAF) Circuit High Input"},
        {"P0104", "Mass or Volume Air Flow (MAF) Circuit Intermittent"},
        {"P0105", "Manifold Absolute Pressure (MAP) / Barometric Pressure Circuit"},
        {"P0106", "MAP / Barometric Pressure Circuit Range/Performance"},
        {"P0107", "MAP / Barometric Pressure Circuit Low Input"},
        {"P0108", "MAP / Barometric Pressure Circuit High Input"},
        {"P0110", "Intake Air Temperature (IAT) Sensor 1 Circuit"},
        {"P0111", "Intake Air Temperature (IAT) Sensor 1 Range/Performance"},
        {"P0112", "Intake Air Temperature (IAT) Sensor 1 Circuit Low"},
        {"P0113", "Intake Air Temperature (IAT) Sensor 1 Circuit High"},
        {"P0115", "Engine Coolant Temperature (ECT) Circuit Malfunction"},
        {"P0116", "Engine Coolant Temperature (ECT) Circuit Range/Performance"},
        {"P0117", "Engine Coolant Temperature (ECT) Circuit Low Input"},
        {"P0118", "Engine Coolant Temperature (ECT) Circuit High Input"},
        {"P0120", "Throttle/Pedal Position Sensor A Circuit Malfunction"},
        {"P0121", "Throttle/Pedal Position Sensor A Circuit Range/Performance"},
        {"P0122", "Throttle/Pedal Position Sensor A Circuit Low Input"},
        {"P0123", "Throttle/Pedal Position Sensor A Circuit High Input"},
        {"P0125", "Insufficient Coolant Temperature for Closed Loop Fuel Control"},
        {"P0128", "Coolant Thermostat (Coolant Temp Below Regulating Temperature)"},
        {"P0130", "O2 Sensor Circuit (Bank 1 Sensor 1)"},
        {"P0131", "O2 Sensor Circuit Low Voltage (Bank 1 Sensor 1)"},
        {"P0132", "O2 Sensor Circuit High Voltage (Bank 1 Sensor 1)"},
        {"P0133", "O2 Sensor Circuit Slow Response (Bank 1 Sensor 1)"},
        {"P0134", "O2 Sensor Circuit No Activity Detected (Bank 1 Sensor 1)"},
        {"P0135", "O2 Sensor Heater Circuit (Bank 1 Sensor 1)"},
        {"P0136", "O2 Sensor Circuit (Bank 1 Sensor 2)"},
        {"P0137", "O2 Sensor Circuit Low Voltage (Bank 1 Sensor 2)"},
        {"P0138", "O2 Sensor Circuit High Voltage (Bank 1 Sensor 2)"},
        {"P0139", "O2 Sensor Circuit Slow Response (Bank 1 Sensor 2)"},
        {"P0140", "O2 Sensor Circuit No Activity Detected (Bank 1 Sensor 2)"},
        {"P0141", "O2 Sensor Heater Circuit (Bank 1 Sensor 2)"},
        {"P0150", "O2 Sensor Circuit (Bank 2 Sensor 1)"},
        {"P0151", "O2 Sensor Circuit Low Voltage (Bank 2 Sensor 1)"},
        {"P0152", "O2 Sensor Circuit High Voltage (Bank 2 Sensor 1)"},
        {"P0153", "O2 Sensor Circuit Slow Response (Bank 2 Sensor 1)"},
        {"P0155", "O2 Sensor Heater Circuit (Bank 2 Sensor 1)"},
        {"P0156", "O2 Sensor Circuit (Bank 2 Sensor 2)"},
        {"P0161", "O2 Sensor Heater Circuit (Bank 2 Sensor 2)"},
        {"P0170", "Fuel Trim Malfunction (Bank 1)"},
        {"P0171", "System Too Lean (Bank 1)"},
        {"P0172", "System Too Rich (Bank 1)"},
        {"P0173", "Fuel Trim Malfunction (Bank 2)"},
        {"P0174", "System Too Lean (Bank 2)"},
        {"P0175", "System Too Rich (Bank 2)"},
        {"P0190", "Fuel Rail Pressure Sensor Circuit"},
        {"P0191", "Fuel Rail Pressure Sensor Circuit Range/Performance"},
        {"P0192", "Fuel Rail Pressure Sensor Circuit Low Input"},
        {"P0193", "Fuel Rail Pressure Sensor Circuit High Input"},

        // Injectors
        {"P0200", "Injector Circuit Open"},
        {"P0201", "Injector Circuit Open - Cylinder 1"},
        {"P0202", "Injector Circuit Open - Cylinder 2"},
        {"P0203", "Injector Circuit Open - Cylinder 3"},
        {"P0204", "Injector Circuit Open - Cylinder 4"},
        {"P0205", "Injector Circuit Open - Cylinder 5"},
        {"P0206", "Injector Circuit Open - Cylinder 6"},
        {"P0207", "Injector Circuit Open - Cylinder 7"},
        {"P0208", "Injector Circuit Open - Cylinder 8"},
        {"P0217", "Engine Coolant Over Temperature Condition"},
        {"P0218", "Transmission Fluid Over Temperature Condition"},
        {"P0219", "Engine Overspeed Condition"},
        {"P0230", "Fuel Pump Primary Circuit"},
        {"P0234", "Turbocharger/Supercharger Overboost Condition"},
        {"P0299", "Turbocharger/Supercharger Underboost Condition"},

        // Ignition & Misfire
        {"P0300", "Random/Multiple Cylinder Misfire Detected"},
        {"P0301", "Cylinder 1 Misfire Detected"},
        {"P0302", "Cylinder 2 Misfire Detected"},
        {"P0303", "Cylinder 3 Misfire Detected"},
        {"P0304", "Cylinder 4 Misfire Detected"},
        {"P0305", "Cylinder 5 Misfire Detected"},
        {"P0306", "Cylinder 6 Misfire Detected"},
        {"P0307", "Cylinder 7 Misfire Detected"},
        {"P0308", "Cylinder 8 Misfire Detected"},
        {"P0325", "Knock Sensor 1 Circuit (Bank 1 or Single Sensor)"},
        {"P0326", "Knock Sensor 1 Circuit Range/Performance"},
        {"P0327", "Knock Sensor 1 Circuit Low Input"},
        {"P0328", "Knock Sensor 1 Circuit High Input"},
        {"P0335", "Crankshaft Position Sensor A Circuit"},
        {"P0336", "Crankshaft Position Sensor A Circuit Range/Performance"},
        {"P0340", "Camshaft Position Sensor A Circuit (Bank 1 or Single Sensor)"},
        {"P0341", "Camshaft Position Sensor A Circuit Range/Performance"},
        {"P0345", "Camshaft Position Sensor A Circuit (Bank 2)"},
        {"P0351", "Ignition Coil A Primary/Secondary Circuit"},
        {"P0352", "Ignition Coil B Primary/Secondary Circuit"},
        {"P0353", "Ignition Coil C Primary/Secondary Circuit"},
        {"P0354", "Ignition Coil D Primary/Secondary Circuit"},

        // Auxiliary Emissions
        {"P0400", "Exhaust Gas Recirculation (EGR) Flow"},
        {"P0401", "Exhaust Gas Recirculation (EGR) Flow Insufficient Detected"},
        {"P0402", "Exhaust Gas Recirculation (EGR) Flow Excessive Detected"},
        {"P0404", "EGR Control Circuit Range/Performance"},
        {"P0420", "Catalyst System Efficiency Below Threshold (Bank 1)"},
        {"P0421", "Warm Up Catalyst Efficiency Below Threshold (Bank 1)"},
        {"P0430", "Catalyst System Efficiency Below Threshold (Bank 2)"},
        {"P0440", "Evaporative Emission (EVAP) System"},
        {"P0441", "EVAP System Incorrect Purge Flow"},
        {"P0442", "EVAP System Leak Detected (Small Leak)"},
        {"P0443", "EVAP System Purge Control Valve Circuit"},
        {"P0446", "EVAP System Vent Control Circuit"},
        {"P0449", "EVAP System Vent Valve/Solenoid Circuit"},
        {"P0451", "EVAP System Pressure Sensor/Switch Range/Performance"},
        {"P0452", "EVAP System Pressure Sensor/Switch Low"},
        {"P0453", "EVAP System Pressure Sensor/Switch High"},
        {"P0455", "EVAP System Leak Detected (Gross Leak / No Flow)"},
        {"P0456", "EVAP System Leak Detected (Very Small Leak)"},
        {"P0460", "Fuel Level Sensor A Circuit"},
        {"P0480", "Cooling Fan 1 Control Circuit"},

        // Vehicle Speed, Idle, Electrical
        {"P0500", "Vehicle Speed Sensor A"},
        {"P0505", "Idle Air Control System"},
        {"P0506", "Idle Air Control System RPM Lower Than Expected"},
        {"P0507", "Idle Air Control System RPM Higher Than Expected"},
        {"P0520", "Engine Oil Pressure Sensor/Switch Circuit"},
        {"P0560", "System Voltage Malfunction"},
        {"P0562", "System Voltage Low"},
        {"P0563", "System Voltage High"},

        // Computer & Output Circuits
        {"P0600", "Serial Communication Link Malfunction"},
        {"P0601", "Internal Control Module Memory Check Sum Error"},
        {"P0606", "ECM/PCM Processor Fault"},
        {"P0620", "Generator Control Circuit"},

        // Transmission
        {"P0700", "Transmission Control System (MIL Request)"},
        {"P0705", "Transmission Range Sensor A Circuit (PRNDL Input)"},
        {"P0715", "Input/Turbine Speed Sensor A Circuit"},
        {"P0720", "Output Speed Sensor Circuit"},
        {"P0730", "Incorrect Gear Ratio"},
        {"P0740", "Torque Converter Clutch Circuit Open"},
        {"P0741", "Torque Converter Clutch Circuit Performance or Stuck Off"},
        {"P0750", "Shift Solenoid A"},
        {"P0755", "Shift Solenoid B"},

        // Common P2xxx & U0xxx
        {"P2004", "Intake Manifold Runner Control Stuck Open (Bank 1)"},
        {"P2096", "Post Catalyst Fuel Trim System Too Lean (Bank 1)"},
        {"P2097", "Post Catalyst Fuel Trim System Too Rich (Bank 1)"},
        {"P2101", "Throttle Actuator Control Motor Circuit Range/Performance"},
        {"P2135", "Throttle/Pedal Position Sensor/Switch A/B Voltage Correlation"},
        {"P2187", "System Too Lean at Idle (Bank 1)"},
        {"P2188", "System Too Rich at Idle (Bank 1)"},
        {"P2195", "O2 Sensor Signal Biased/Stuck Lean (Bank 1 Sensor 1)"},
        {"P2196", "O2 Sensor Signal Biased/Stuck Rich (Bank 1 Sensor 1)"},
        {"P2270", "O2 Sensor Signal Biased/Stuck Lean (Bank 1 Sensor 2)"},
        {"P2271", "O2 Sensor Signal Biased/Stuck Rich (Bank 1 Sensor 2)"},
        {"U0001", "High Speed CAN Communication Bus"},
        {"U0100", "Lost Communication With ECM/PCM A"},
        {"U0101", "Lost Communication With TCM"},
        {"U0121", "Lost Communication With Anti-Lock Brake System (ABS) Module"},
        {"U0140", "Lost Communication With Body Control Module"},
        {"U0155", "Lost Communication With Instrument Panel Cluster (IPC)"}
    };

    if (auto it = kKnown.find(code); it != kKnown.end()) {
        return it->second;
    }

    if (code.size() != 5) return "Unknown Diagnostic Trouble Code";

    std::string domain;
    switch (code[0]) {
        case 'P': domain = "Powertrain"; break;
        case 'C': domain = "Chassis"; break;
        case 'B': domain = "Body"; break;
        case 'U': domain = "Network / CAN"; break;
        default:  domain = "Unknown"; break;
    }

    const bool generic = (code[1] == '0' || code[1] == '2');
    std::string scope = generic ? "Generic SAE" : "Manufacturer-Specific";

    std::string subsystem;
    if (code[0] == 'P') {
        switch (code[2]) {
            case '0': case '1': case '2': subsystem = "Fuel & Air Metering"; break;
            case '3': subsystem = "Ignition / Misfire"; break;
            case '4': subsystem = "Auxiliary Emissions Controls"; break;
            case '5': subsystem = "Vehicle Speed & Idle Control"; break;
            case '6': subsystem = "Computer & Auxiliary Outputs"; break;
            case '7': case '8': case '9': subsystem = "Transmission"; break;
            default: subsystem = "Powertrain Subsystem"; break;
        }
        return domain + " (" + scope + ") - " + subsystem;
    }
    return domain + " (" + scope + ") Fault";
}

} // namespace elm
