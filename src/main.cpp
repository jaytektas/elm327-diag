#include "ui/MainWindow.h"

#include <j/app/JAppUpdater.h>
#include <j/app/JAppWindow.h>
#include <j/config/Settings.h>
#include <j/core/GenesisComponents.h>
#include <j/core/Log.h>

#include <cstdlib>
#include <filesystem>
#include <string>

#ifndef ELM_APP_VERSION
#define ELM_APP_VERSION "0.1.0"
#endif

int main() {
    jf::JLog::instance().setGlobalLevel(jf::JLogLevel::Info);

    // Persistent app settings (stores skipped release version & update preferences).
    if (const char* home = std::getenv("HOME"); home && *home) {
        std::filesystem::path cfgDir = std::filesystem::path(home) / ".config" / "elm327-diag";
        std::error_code ec;
        std::filesystem::create_directories(cfgDir, ec);
        jf::JSettings::instance().setPath(cfgDir / "settings.json").loadJson();
    }

    jf::JGuiApplication app;
    jf::JAppWindow win(std::string("ELM327 OBD-II Diagnostics v") + ELM_APP_VERSION, 1280, 800);
    if (!win.valid()) {
        JLOGC("elm.app", jf::JLogLevel::Error) << "Failed to initialize JAppWindow / Vulkan HAL";
        return 1;
    }

    jf::JAppUpdater updater(win, {
        "ELM327 Diagnostics",
        ELM_APP_VERSION,
        "https://api.github.com/repos/jaytektas/elm327-diag/releases/latest",
        "ELM327_UPDATE_URL",
        "updates.beta"
    });

    elm::MainWindow mainWin(app, win, [&updater] { updater.check(true); });

    // Silent check on startup — only prompts if a newer GitHub release exists.
    if (jf::JSettings::instance().get<bool>("updates.checkOnStartup", true)) {
        updater.check(false);
    }

    const int rc = win.run();

    jf::JSettings::instance().saveJson();
    updater.installStaged();
    return rc;
}
