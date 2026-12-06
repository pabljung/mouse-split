#pragma once

#include <filesystem>

class QGuiApplication;
class QQuickWindow;
class QtBridge;

void run_smoke_test(QGuiApplication& app, QtBridge& bridge, QQuickWindow& window,
                    const std::filesystem::path& preferences_path);
