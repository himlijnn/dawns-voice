// SPDX-License-Identifier: MPL-2.0

#include "core/config_store.hpp"
#include "gui/main_window.hpp"
#include "platform/single_instance.hpp"

#include <QApplication>
#include <QTimer>
#include <string_view>

int main(int argc, char** argv) {
    bool smokeTestGui = false;
    bool restarting = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--smoke-test-gui") smokeTestGui = true;
        if (arg == "--restarting")     restarting = true;
    }

    dawn::platform::SingleInstanceGuard singleInstance;
    if (!smokeTestGui && !singleInstance.tryAcquire(restarting)) {
        singleInstance.notifyExistingInstance();
        return 0;
    }

    dawn::AppPreferences prefs = dawn::ConfigStore::loadPreferences();
    dawn::VoiceFXParams params;
    if (!dawn::ConfigStore::loadPreset(prefs.lastPreset, params)) {
        params.resetDefaults();
        prefs.lastPreset = dawn::kDefaultPresetName;
    }
    dawn::VoiceFXTelemetry telemetry;

    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::RoundPreferFloor);
    QApplication app(argc, argv);
    app.setApplicationName("Dawn's Voice");

    dawn::gui::MainWindow win(params, telemetry, prefs);
    if (!smokeTestGui) {
        singleInstance.setWakeupCallback([&win] { win.bringToFront(); });
        win.setBeforeRestartCallback([&singleInstance] { singleInstance.release(); });
    }
    win.show();
    if (smokeTestGui) {
        QTimer::singleShot(250, &win, [&win] { win.forceQuit(); });
    }
    return app.exec();
}
