#include "qt_bridge.hpp"
#include "smoke_test.hpp"

#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>

#include <optional>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("MouseSplit"));
    QGuiApplication::setApplicationVersion(QStringLiteral(MOUSESPLIT_VERSION));
    QGuiApplication::setOrganizationName(QStringLiteral("MouseSplit"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/branding/app-icon.png")));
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
    window->setIcon(QGuiApplication::windowIcon());
    bridge.attach(window);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &bridge, &QtBridge::shutdown);
    if (smoke) run_smoke_test(app, bridge, *window, test_preferences);
    if (capture > 0) {
        if (capture + 1 >= args.size()) return 1;
        const int page_index = static_cast<int>(args.indexOf(QStringLiteral("--page")));
        if (page_index > 0 && page_index + 1 < args.size()) {
            window->setProperty("page", args[page_index + 1].toInt());
        }
        if (args.contains(QStringLiteral("--compact"))) {
            window->resize(window->minimumWidth(), window->minimumHeight());
        }
        if (args.contains(QStringLiteral("--appearance"))) {
            if (!QMetaObject::invokeMethod(window, "showAppearancePreview")) return 1;
        }
        const auto path = args[capture + 1];
        QTimer::singleShot(900, window, [&app, window, path] {
            const auto shot = window->grabWindow();
            app.exit(!shot.isNull() && shot.save(path) ? 0 : 1);
        });
    }
    return app.exec();
}
