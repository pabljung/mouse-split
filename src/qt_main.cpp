#include "qt_bridge.hpp"

#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <cstdio>
#include <optional>

namespace {

QQuickItem* visual_child(QQuickItem& parent, const QString& name) {
    if (parent.objectName() == name) return &parent;
    for (auto* child : parent.childItems()) {
        if (auto* match = visual_child(*child, name)) return match;
    }
    return nullptr;
}

bool smoke_drag(QQuickWindow& window, const QString& device_id, int monitor) {
    auto* row = visual_child(*window.contentItem(), QStringLiteral("mouseRow-") + device_id);
    auto* tile = visual_child(*window.contentItem(), QStringLiteral("monitorTile%1").arg(monitor));
    if (!row || !tile) return false;
    const auto origin = row->mapToScene(QPointF(70, row->height() / 2));
    const auto target = tile->mapToScene(QPointF(tile->width() / 2, tile->height() / 2));
    const auto send = [&window](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons buttons) {
        QMouseEvent event(type, at, window.mapToGlobal(at), button, buttons, Qt::NoModifier);
        QCoreApplication::sendEvent(&window, &event);
        QCoreApplication::processEvents();
    };
    send(QEvent::MouseButtonPress, origin, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseMove, origin + QPointF(14, 0), Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseMove, target, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, target, Qt::LeftButton, Qt::NoButton);
    return true;
}

void smoke_test(QGuiApplication& app, QtBridge& bridge, QQuickWindow& window,
                const std::filesystem::path& preferences_path) {
    QTimer::singleShot(180, &window, [&, preferences_path] {
        const auto failed = [&app](const char* step) {
            std::fprintf(stderr, "Qt smoke failed: %s\n", step);
            app.exit(1);
        };
        if (bridge.error()) { failed("controller startup"); return; }
        const auto profile_count = bridge.profiles().size();
        bridge.addProfile(QStringLiteral("Perfil de teste"));
        if (bridge.profiles().size() != profile_count + 1) { failed("create profile"); return; }
        bridge.renameProfile(QStringLiteral("Perfil renomeado"));
        if (bridge.profiles().last() != QStringLiteral("Perfil renomeado")) { failed("rename profile"); return; }
        bridge.deleteProfile();
        if (bridge.profiles().size() != profile_count) { failed("delete profile"); return; }
        bridge.setTheme(2);
        if (!bridge.dark()) { failed("dark theme"); return; }
        bridge.setTheme(1);
        if (bridge.dark()) { failed("light theme"); return; }
        bridge.beginStep();
        bridge.setVerdict(QStringLiteral("Aprovado"));
        if (!bridge.stepResult().startsWith(QStringLiteral("Aprovado"))) { failed("diagnostic verdict"); return; }
        if (!bridge.deviceCount() || bridge.monitors().isEmpty()) {
            qInfo("Qt smoke: no test mouse or monitor; observation skipped.");
            app.exit(0);
            return;
        }
        const auto id = bridge.deviceAt(0).value("deviceId").toString();
        const int monitor = static_cast<int>(bridge.monitors().size()) - 1;
        if (!smoke_drag(window, id, monitor)) { failed("missing drag item or monitor"); return; }
        if (!bridge.deviceAt(0).value("assigned").toBool()) { failed("drag did not assign"); return; }
        bridge.saveDevice(id, QStringLiteral("Mouse de teste"), 125, true, QStringLiteral("#7766ee"),
                          true, 0, {monitor}, monitor);
        bridge.refresh();
        const auto mouse = bridge.deviceAt(0);
        if (bridge.error() || !mouse.value("assigned").toBool() ||
            mouse.value("monitorIndex").toInt() != monitor ||
            mouse.value("customName").toString() != QStringLiteral("Mouse de teste") ||
            mouse.value("sensitivity").toInt() != 125 || !mouse.value("swapButtons").toBool() ||
            !mouse.value("showName").toBool() || mouse.value("accessMode").toInt() != 0) {
            failed("mapping and mouse preferences");
            return;
        }
        try {
            const auto saved = ms::load_preferences(preferences_path);
            const auto& saved_devices = saved.profiles[saved.selected].devices;
            const auto record = std::find_if(saved_devices.begin(), saved_devices.end(), [](const auto& entry) {
                const auto& device = entry.second;
                return device.name == L"Mouse de teste" && device.tuning.sensitivity_milli == 1250 &&
                       device.tuning.swap_buttons && device.tuning.color == 0x7766ee && !device.monitor.empty() &&
                       device.show_name;
            });
            if (record == saved_devices.end()) {
                std::fprintf(stderr, "Qt smoke: %zu saved device entries\n", saved_devices.size());
                failed("reload preferences from disk");
                return;
            }
        } catch (const std::exception& exception) {
            qWarning("Qt smoke: %s", exception.what());
            failed("open test preferences");
            return;
        }
        auto* split = visual_child(*window.contentItem(), QStringLiteral("splitSessionButton"));
        if (!split || split->isEnabled() != (bridge.deviceCount() > 1)) {
            failed("default free access should allow native routing with two inputs");
            return;
        }
        if (bridge.deviceCount() > 1) {
            for (int index = 1; index < bridge.deviceCount(); ++index) {
                bridge.assign(bridge.deviceAt(index).value("deviceId").toString(), monitor);
            }
            if (!split->isEnabled()) { failed("multiple mouses must be allowed on one display"); return; }
        }
        if (monitor > 0) {
            bridge.saveDevice(id, QStringLiteral("Mouse de teste"), 125, true, QStringLiteral("#7766ee"),
                              true, 2, {0, monitor}, monitor);
            bridge.refresh();
            const auto multi = bridge.deviceAt(0);
            if (multi.value("accessMode").toInt() != 2 ||
                multi.value("allowedMonitorIndexes").toList().size() != 2) {
                failed("selected monitor subset");
                return;
            }
        }
        auto* button = visual_child(*window.contentItem(), QStringLiteral("startStopButton"));
        if (!button || !QMetaObject::invokeMethod(button, "clicked")) { failed("start button"); return; }
        if (!bridge.running()) { failed("session did not start"); return; }
        QTimer::singleShot(600, &window, [&] { bridge.stopSession(); });
        QObject::connect(&bridge, &QtBridge::sessionChanged, &window, [&] {
            if (!bridge.running()) {
                const bool ok = bridge.sessionStarted() && bridge.sessionOutcome() == 0 &&
                                !bridge.error() && bridge.status().contains(QStringLiteral("Detecção automática ativa"));
                qInfo("Qt smoke: %s", ok ? "drag, preferences and native session passed" : "session failed");
                app.exit(ok ? 0 : 1);
            }
        });
    });
    QTimer::singleShot(7000, &app, [&app] { app.exit(1); });
}

} // namespace

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("MouseSplit"));
    QGuiApplication::setApplicationVersion(QStringLiteral("0.5.0"));
    QGuiApplication::setOrganizationName(QStringLiteral("MouseSplit"));
    const auto args = app.arguments();
    const bool smoke = args.contains(QStringLiteral("--smoke"));
    const int light_shot = static_cast<int>(args.indexOf(QStringLiteral("--screenshot")));
    const int dark_shot = static_cast<int>(args.indexOf(QStringLiteral("--screenshot-dark")));
    const int capture = light_shot > 0 ? light_shot : dark_shot;
    std::optional<QTemporaryDir> test_directory;
    std::filesystem::path test_preferences;
    if (smoke) {
        test_directory.emplace();
        if (!test_directory->isValid()) return 1;
        test_preferences = test_directory->filePath(QStringLiteral("preferences.txt")).toStdWString();
    }
    QtBridge bridge(smoke || capture > 0, test_preferences);
    if (capture > 0) bridge.setTheme(dark_shot > 0 ? 2 : 1);
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("mouseSplit"), QVariant::fromValue(&bridge)}});
    engine.loadFromModule(QStringLiteral("MouseSplit"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) return 1;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (!window) return 1;
    bridge.attach(window);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &bridge, &QtBridge::shutdown);
    if (smoke) smoke_test(app, bridge, *window, test_preferences);
    if (capture > 0) {
        if (capture + 1 >= args.size()) return 1;
        const int page_index = static_cast<int>(args.indexOf(QStringLiteral("--page")));
        if (page_index > 0 && page_index + 1 < args.size()) {
            window->setProperty("page", args[page_index + 1].toInt());
        }
        if (args.contains(QStringLiteral("--compact"))) {
            window->resize(window->minimumWidth(), window->minimumHeight());
        }
        const auto path = args[capture + 1];
        QTimer::singleShot(900, window, [&app, window, path] {
            const auto shot = window->grabWindow();
            app.exit(!shot.isNull() && shot.save(path) ? 0 : 1);
        });
    }
    return app.exec();
}
