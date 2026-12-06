#include "smoke_test.hpp"

#include "qt_bridge.hpp"
#include "resource_ids.h"

#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cstdio>
#include <exception>

namespace {

bool has_portable_icon() {
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_MAINFRAME), RT_GROUP_ICON);
    if (!resource) return false;
    const auto data = static_cast<const unsigned char*>(LockResource(LoadResource(module, resource)));
    // The icon resource stores a 256 px dimension as zero in its one-byte size field.
    constexpr std::array sizes{16, 24, 32, 48, 64, 128, 0};
    constexpr auto header = 6u;
    constexpr auto entry = 14u;
    if (!data || SizeofResource(module, resource) < header + entry * sizes.size() ||
        data[4] != sizes.size() || data[5] != 0) return false;
    const auto has_size = [data, &sizes](int size) {
        for (std::size_t i = 0; i < sizes.size(); ++i) {
            const auto offset = header + entry * i;
            if (data[offset] == size && data[offset + 1] == size) return true;
        }
        return false;
    };
    return std::all_of(sizes.begin(), sizes.end(), has_size);
}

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

} // namespace

void run_smoke_test(QGuiApplication& app, QtBridge& bridge, QQuickWindow& window,
                const std::filesystem::path& preferences_path) {
    QTimer::singleShot(180, &window, [&, preferences_path] {
        const auto failed = [&app](const char* step) {
            std::fprintf(stderr, "Qt smoke failed: %s\n", step);
            app.exit(1);
        };
        if (!has_portable_icon() || window.icon().isNull()) { failed("portable icon"); return; }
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
        window.setProperty("page", 2);
        auto* inventory_button = visual_child(*window.contentItem(), QStringLiteral("inventoryButton"));
        auto* inventory_popup = window.findChild<QObject*>(QStringLiteral("inventoryPopup"));
        if (!inventory_button || !inventory_popup ||
            !QMetaObject::invokeMethod(inventory_button, "clicked") ||
            !inventory_popup->property("visible").toBool() ||
            !QMetaObject::invokeMethod(inventory_popup, "close")) {
            failed("diagnostics inventory"); return;
        }
        window.setProperty("page", 0);
        if (!bridge.deviceCount() || bridge.monitors().isEmpty()) {
            qInfo("Qt smoke: no test mouse or monitor; observation skipped.");
            app.exit(0);
            return;
        }
        const auto id = bridge.deviceAt(0).value("deviceId").toString();
        const int monitor = static_cast<int>(bridge.monitors().size()) - 1;
        if (!smoke_drag(window, id, monitor)) { failed("missing drag item or monitor"); return; }
        if (!bridge.deviceAt(0).value("assigned").toBool()) { failed("drag did not assign"); return; }
        const QVariantMap appearance{{"scale", 145}, {"opacity", 80}, {"outlineWidth", 3},
            {"outlineColor", QStringLiteral("#e6eef8")}, {"style", 2}, {"nameSize", 19},
            {"nameOpacity", 75}, {"namePosition", 4}, {"shadow", true}, {"clickHighlight", true}};
        int saved_toasts = 0;
        int error_toasts = 0;
        const auto toast_connection = QObject::connect(&bridge, &QtBridge::toast, &window,
                [&](const QString& kind, const QString&, const QString&) {
            if (kind == QStringLiteral("success")) ++saved_toasts;
            if (kind == QStringLiteral("error")) ++error_toasts;
        });
        auto invalid = appearance;
        invalid[QStringLiteral("scale")] = 300;
        const auto saved_appearance = bridge.saveDevice(id, QStringLiteral("Mouse de teste"), 125,
                     true, QStringLiteral("#7766ee"), true, 0, {monitor}, monitor, appearance);
        const auto accepted_invalid = bridge.saveDevice(id, QStringLiteral("Mouse de teste"), 125,
                     true, QStringLiteral("#7766ee"), true, 0, {monitor}, monitor, invalid);
        QObject::disconnect(toast_connection);
        if (!saved_appearance || accepted_invalid || saved_toasts != 1 || error_toasts != 1) {
            failed("appearance validation and notifications"); return;
        }
        bridge.refresh();
        const auto mouse = bridge.deviceAt(0);
        if (bridge.error() || !mouse.value("assigned").toBool() ||
            mouse.value("monitorIndex").toInt() != monitor ||
            mouse.value("customName").toString() != QStringLiteral("Mouse de teste") ||
            mouse.value("sensitivity").toInt() != 125 || !mouse.value("swapButtons").toBool() ||
            !mouse.value("showName").toBool() || mouse.value("accessMode").toInt() != 0 ||
            !mouse.value("configured").toBool() || mouse.value("appearance").toMap() != appearance) {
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
                       device.show_name && device.appearance.scale_percent == 145 &&
                       device.appearance.outline_color == 0xe6eef8 && device.appearance.click_highlight;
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
        if (!QMetaObject::invokeMethod(&window, "showAppearancePreview")) {
            failed("open appearance editor"); return;
        }
        auto* editor = visual_child(*window.contentItem(), QStringLiteral("appearancePanel"));
        auto* save = visual_child(*window.contentItem(), QStringLiteral("saveMouseButton"));
        if (!editor || !save || save->isEnabled() ||
            !QMetaObject::invokeMethod(editor, "usePreset", Q_ARG(QVariant, QVariant(2))) ||
            !save->isEnabled() || !QMetaObject::invokeMethod(save, "clicked") || save->isEnabled() ||
            bridge.deviceAt(0).value("appearance").toMap().value("scale").toInt() != 135) {
            failed("QML appearance draft and confirmed save"); return;
        }
        window.setProperty("page", 0);
        if (!bridge.resetAppearance(id)) { failed("reset appearance"); return; }
        const auto reset = bridge.deviceAt(0);
        if (reset.value("customName").toString() != QStringLiteral("Mouse de teste") ||
            reset.value("monitorIndex").toInt() != monitor || reset.value("showName").toBool() ||
            reset.value("appearance").toMap().value("scale").toInt() != 100 ||
            reset.value("appearance").toMap().value("clickHighlight").toBool()) {
            failed("reset must keep alias and mapping"); return;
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
                qInfo("Qt smoke: %s", ok ? "icon, drag, appearance, notifications and native session passed" : "session failed");
                app.exit(ok ? 0 : 1);
            }
        });
    });
    QTimer::singleShot(7000, &app, [&app] { app.exit(1); });
}
