#include "qt_bridge.hpp"

#include <commdlg.h>
#include <shellapi.h>

#include <QColor>
#include <QGuiApplication>
#include <QStyleHints>
#include <QWindow>

#include <algorithm>
#include <array>
#include <stdexcept>

namespace {

constexpr UINT tray_message = WM_APP + 20;
constexpr UINT tray_icon = 1;
constexpr int activity_ms = 1500;
constexpr std::array roles{"deviceId", "name", "customName", "monitorIndex", "assigned",
    "active", "identified", "accent", "customColor", "sensitivity", "swapButtons", "position",
    "movements", "buttons", "wheels", "details", "showName", "accessMode", "accessReady",
    "accessSummary", "allowedMonitorIndexes"};

QString text(const std::wstring& value) { return QString::fromStdWString(value); }

std::size_t device_number(const QString& id) {
    bool valid = false;
    const auto number = id.toULongLong(&valid);
    if (!valid || !number) throw std::runtime_error("Selecione um mouse conectado.");
    return static_cast<std::size_t>(number);
}

QColor color_from_rgb(std::uint32_t rgb) {
    return QColor::fromRgb(static_cast<QRgb>(rgb));
}

} // namespace

int DeviceList::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant DeviceList::data(const QModelIndex& index, int role) const {
    const int field = role == Qt::DisplayRole ? 1 : role - Qt::UserRole;
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount() ||
        field < 0 || static_cast<std::size_t>(field) >= roles.size()) return {};
    return rows_[index.row()].value(QLatin1String(roles[static_cast<std::size_t>(field)]));
}

QHash<int, QByteArray> DeviceList::roleNames() const {
    QHash<int, QByteArray> names;
    for (std::size_t index = 0; index < roles.size(); ++index) {
        names.insert(Qt::UserRole + static_cast<int>(index), roles[index]);
    }
    return names;
}

QVariantMap DeviceList::at(int index) const {
    return index < 0 || index >= rowCount() ? QVariantMap{} : rows_[index];
}

bool DeviceList::replace(QList<QVariantMap> rows) {
    if (rows.size() != rows_.size() || !std::equal(rows.cbegin(), rows.cend(), rows_.cbegin(),
        [](const auto& first, const auto& second) { return first.value("deviceId") == second.value("deviceId"); })) {
        beginResetModel();
        rows_ = std::move(rows);
        endResetModel();
        return true;
    }
    bool updated = false;
    for (int row = 0; row < rowCount(); ++row) {
        if (rows_[row] == rows[row]) continue;
        QList<int> changes;
        for (std::size_t field = 0; field < roles.size(); ++field) {
            const QLatin1String key(roles[field]);
            if (rows_[row].value(key) != rows[row].value(key)) {
                changes.append(Qt::UserRole + static_cast<int>(field));
            }
        }
        rows_[row] = std::move(rows[row]);
        emit dataChanged(index(row), index(row), changes);
        updated = true;
    }
    return updated;
}

QtBridge::QtBridge(bool smoke, const std::filesystem::path& test_preferences)
    : workspace_(GetModuleHandleW(nullptr), smoke, test_preferences), smoke_(smoke) {
    update_timer_.setSingleShot(true);
    expiry_timer_.setSingleShot(true);
    label_timer_.setSingleShot(true);
    connect(&update_timer_, &QTimer::timeout, this, &QtBridge::tick);
    connect(&expiry_timer_, &QTimer::timeout, this, &QtBridge::publishDevices);
    connect(&label_timer_, &QTimer::timeout, this, [this] { workspace_.close_labels(); });
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, &QtBridge::themeChanged);
    workspace_.set_wakeup([this] { schedule(); });
    runCommand([this] { workspace_.initialize(); });
}

QtBridge::~QtBridge() {
    workspace_.set_wakeup({});
    shutdown();
}

void QtBridge::attach(QWindow* window) {
    window_ = reinterpret_cast<HWND>(window->winId());
    if (smoke_) return;
    taskbar_message_ = RegisterWindowMessageW(L"TaskbarCreated");
    QCoreApplication::instance()->installNativeEventFilter(this);
    addTray();
}

void QtBridge::shutdown() {
    if (window_ && !smoke_) QCoreApplication::instance()->removeNativeEventFilter(this);
    removeTray();
    window_ = nullptr;
    workspace_.request_stop();
    workspace_.close_labels();
}

QStringList QtBridge::profiles() const {
    QStringList values;
    for (const auto& profile : workspace_.preferences().profiles) values.append(text(profile.name));
    return values;
}

int QtBridge::profileIndex() const { return static_cast<int>(workspace_.preferences().selected); }
int QtBridge::theme() const { return static_cast<int>(workspace_.preferences().theme); }
bool QtBridge::dark() const {
    const auto selected = workspace_.preferences().theme;
    return selected == ms::Theme::dark ||
           (selected == ms::Theme::automatic && QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
}
QString QtBridge::status() const { return text(workspace_.status()); }
QString QtBridge::desktop() const { return text(workspace_.desktop().description); }
QString QtBridge::metrics() const { return text(workspace_.metrics()); }
QString QtBridge::stepResult() const { return text(workspace_.result(step_index_)); }
QString QtBridge::stepInstructions() const {
    return QString::fromWCharArray(ms::diagnostic_steps[static_cast<std::size_t>(step_index_)].instructions);
}

QStringList QtBridge::events() const {
    QStringList recent;
    for (const auto& event : workspace_.events()) recent.append(text(event));
    return recent;
}

QStringList QtBridge::steps() const {
    QStringList labels;
    for (const auto& step : ms::diagnostic_steps) labels.append(QString::fromWCharArray(step.title));
    return labels;
}

void QtBridge::publishDevices() {
    const auto now = GetTickCount64();
    int expiry = activity_ms + 1;
    QList<QVariantMap> rows;
    for (std::size_t index = 0; index < workspace_.devices().size(); ++index) {
        const auto& row = workspace_.devices()[index];
        const auto& device = workspace_.inventory()[index];
        const auto& tuning = row.preferences.tuning;
        const bool active = row.activity && row.activity <= now && now - row.activity < activity_ms;
        if (active) expiry = (std::min)(expiry, activity_ms - static_cast<int>(now - row.activity));
        const QString id = QString::number(row.number);
        const auto name = text(row.preferences.name);
        const auto color = color_from_rgb(ms::cursor_color(row.number - 1, tuning.color));
        const auto position = row.seen ? QStringLiteral("%1, %2").arg(row.position.x).arg(row.position.y)
                                      : QStringLiteral("—");
        const auto details = QStringLiteral("%1 botões · %2 · roda horizontal %3")
            .arg(device.buttons)
            .arg(device.sample_rate ? QStringLiteral("%1 Hz informados").arg(device.sample_rate)
                                    : QStringLiteral("frequência não informada"))
            .arg(device.horizontal_wheel ? QStringLiteral("sim") : QStringLiteral("não"));
        QVariantList allowed;
        for (int monitor : row.allowed_monitors) allowed.append(monitor);
        QString access_summary;
        if (!row.access_ready) access_summary = QStringLiteral("Telas indisponíveis");
        else if (row.preferences.access == ms::MonitorAccess::all) access_summary = QStringLiteral("Todas as telas");
        else if (row.preferences.access == ms::MonitorAccess::selected)
            access_summary = QStringLiteral("%1 telas").arg(allowed.size());
        else access_summary = QStringLiteral("Tela %1").arg(row.monitor + 1);
        rows.push_back({{"deviceId", id}, {"name", name.isEmpty() ? QStringLiteral("Mouse %1").arg(id) : name},
            {"customName", name}, {"monitorIndex", row.monitor}, {"assigned", row.assigned}, {"active", active},
            {"identified", row.activity != 0}, {"accent", color},
            {"customColor", tuning.color == ms::automatic_color ? QString{} : color.name()},
            {"sensitivity", tuning.sensitivity_milli / 10}, {"swapButtons", tuning.swap_buttons},
            {"position", position}, {"movements", QVariant::fromValue<qulonglong>(row.movements)},
            {"buttons", QVariant::fromValue<qulonglong>(row.buttons)}, {"wheels", QVariant::fromValue<qulonglong>(row.wheels)},
            {"details", details}, {"showName", row.preferences.show_name},
            {"accessMode", static_cast<int>(row.preferences.access)}, {"accessReady", row.access_ready},
            {"accessSummary", access_summary}, {"allowedMonitorIndexes", allowed}});
    }
    if (devices_.replace(std::move(rows))) {
        ++device_revision_;
        emit devicesChanged();
    }
    if (expiry < activity_ms + 1) expiry_timer_.start(expiry);
    else expiry_timer_.stop();
}

void QtBridge::publishMonitors() {
    QVariantList values;
    for (std::size_t index = 0; index < workspace_.monitors().size(); ++index) {
        const auto& monitor = workspace_.monitors()[index];
        const auto& bounds = monitor.bounds;
        const auto width = bounds.right - bounds.left;
        const auto height = bounds.bottom - bounds.top;
        const auto dpi = workspace_.monitor_dpi()[index];
        const QString scale = dpi ? QStringLiteral("%1%").arg(MulDiv(static_cast<int>(dpi), 100, 96)) : QString{};
        values.append(QVariantMap{{"index", static_cast<int>(index)},
            {"name", QStringLiteral("Tela %1").arg(index + 1)}, {"x", static_cast<int>(bounds.left)},
            {"y", static_cast<int>(bounds.top)}, {"width", static_cast<int>(width)}, {"height", static_cast<int>(height)},
            {"primary", monitor.primary}, {"dpi", dpi}, {"scale", scale},
            {"resolution", QStringLiteral("%1 × %2").arg(width).arg(height)},
            {"refreshHz", monitor.refresh_hz}});
    }
    if (values == monitors_) return;
    monitors_ = std::move(values);
    emit monitorsChanged();
}

void QtBridge::publishSession() {
    const auto status_text = status();
    if (last_status_ == status_text && last_error_ == error() && last_running_ == running()) return;
    last_status_ = status_text;
    last_running_ = running();
    last_error_ = error();
    emit sessionChanged();
}

void QtBridge::schedule() {
    if (!update_timer_.isActive()) update_timer_.start(65);
}

void QtBridge::tick() {
    try {
        const auto changed = workspace_.advance(diagnostics_visible_);
        retry_attempt_ = 0;
        if (changed.monitors) publishMonitors();
        if (changed.devices) publishDevices();
        if (changed.diagnostics) emit diagnosticsChanged();
    } catch (const std::exception& exception) {
        workspace_.report_error(QString::fromUtf8(exception.what()).toStdWString());
        constexpr std::array retry_intervals{125, 250, 500, 2000};
        if (!running()) {
            update_timer_.start(retry_intervals[static_cast<std::size_t>(retry_attempt_)]);
            retry_attempt_ = (std::min)(retry_attempt_ + 1, static_cast<int>(retry_intervals.size() - 1));
        }
    }
    publishSession();
    if (running() || diagnostics_visible_) schedule();
}

void QtBridge::runCommand(const std::function<void()>& command, bool preferences) {
    bool applied = false;
    try {
        command();
        applied = true;
        publishMonitors();
        publishDevices();
    } catch (const std::exception& exception) {
        workspace_.report_error(QString::fromUtf8(exception.what()).toStdWString());
    }
    publishSession();
    if (preferences && applied) {
        emit preferencesChanged();
        emit themeChanged();
    }
    emit diagnosticsChanged();
    schedule();
}

void QtBridge::assign(const QString& id, int monitor) {
    runCommand([&] { workspace_.assign(device_number(id), monitor); }, true);
}
void QtBridge::identifyMonitors() {
    runCommand([&] { workspace_.identify_monitors(); label_timer_.start(3000); });
}
void QtBridge::startSession(int mode) { runCommand([&] { workspace_.start_session(mode); }); }
void QtBridge::stopSession() { runCommand([&] { workspace_.request_stop(); }); }
void QtBridge::refresh() { runCommand([&] { workspace_.refresh(); }); }
void QtBridge::selectProfile(int index) { runCommand([&] { workspace_.select_profile(index); }, true); }
void QtBridge::addProfile(const QString& name) { runCommand([&] { workspace_.add_profile(name.toStdWString()); }, true); }
void QtBridge::renameProfile(const QString& name) { runCommand([&] { workspace_.rename_profile(name.toStdWString()); }, true); }
void QtBridge::deleteProfile() { runCommand([&] { workspace_.delete_profile(); }, true); }
void QtBridge::setTheme(int index) {
    if (index < 0 || index > 2) return;
    runCommand([&] { workspace_.set_theme(static_cast<ms::Theme>(index)); }, true);
}
void QtBridge::setAutoStart(bool enabled) { runCommand([&] { workspace_.set_auto_start(enabled); }, true); }

QString QtBridge::chooseColor(const QString& initial) {
    if (running()) return initial;
    const QColor color(initial);
    const auto start = color.isValid() ? color : QColor(QStringLiteral("#5664de"));
    std::array<COLORREF, 16> presets{};
    for (std::size_t index = 0; index < presets.size(); ++index) {
        const auto sample = color_from_rgb(ms::cursor_color(index));
        presets[index] = RGB(sample.red(), sample.green(), sample.blue());
    }
    CHOOSECOLORW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window_;
    dialog.rgbResult = RGB(start.red(), start.green(), start.blue());
    dialog.lpCustColors = presets.data();
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&dialog)) return initial;
    return QColor(GetRValue(dialog.rgbResult), GetGValue(dialog.rgbResult), GetBValue(dialog.rgbResult)).name();
}

void QtBridge::saveDevice(const QString& id, const QString& name, int sensitivity,
                          bool swap, const QString& customColor, bool showName,
                          int accessMode, const QVariantList& allowedMonitors, int preferredMonitor) {
    runCommand([&] {
        const QColor color(customColor);
        if (!customColor.isEmpty() && (!color.isValid() || color.alpha() != 255)) {
            throw std::runtime_error("Use uma cor no formato #RRGGBB.");
        }
        if (sensitivity < 25 || sensitivity > 400) {
            throw std::runtime_error("Use sensibilidade entre 25% e 400%.");
        }
        const auto rgb = customColor.isEmpty() ? ms::automatic_color : color.rgb() & 0xffffffu;
        if (accessMode < 0 || accessMode > 2) throw std::runtime_error("Escolha uma regra de acesso às telas.");
        std::vector<int> allowed;
        for (const auto& entry : allowedMonitors) {
            bool valid = false;
            const int monitor = entry.toInt(&valid);
            if (!valid) throw std::runtime_error("Índice de tela inválido.");
            allowed.push_back(monitor);
        }
        workspace_.save_device(device_number(id), name.toStdWString(), {sensitivity * 10, swap, rgb},
                               showName, static_cast<ms::MonitorAccess>(accessMode), allowed, preferredMonitor);
    }, true);
}

void QtBridge::selectStep(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= ms::diagnostic_steps.size()) return;
    step_index_ = index;
    emit diagnosticsChanged();
}
void QtBridge::beginStep() { runCommand([&] { workspace_.begin_step(step_index_); }); }
void QtBridge::setVerdict(const QString& verdict) {
    runCommand([&] { workspace_.set_verdict(step_index_, verdict.toStdWString()); });
}
void QtBridge::setDiagnosticsVisible(bool visible) {
    diagnostics_visible_ = visible;
    if (visible) schedule();
}

void QtBridge::exportCsv() {
    if (running()) return;
    runCommand([&] {
        std::array<wchar_t, 4096> path{};
        wcscpy_s(path.data(), path.size(), L"mousesplit-diagnostico.csv");
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window_;
        dialog.lpstrFilter = L"Diagnóstico CSV (*.csv)\0*.csv\0\0";
        dialog.lpstrFile = path.data();
        dialog.nMaxFile = static_cast<DWORD>(path.size());
        dialog.lpstrDefExt = L"csv";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetSaveFileNameW(&dialog)) workspace_.export_csv(path.data());
        else if (CommDlgExtendedError()) throw std::runtime_error("Não foi possível abrir o diálogo de exportação.");
    });
}

void QtBridge::addTray() {
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = window_;
    icon.uID = tray_icon;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = tray_message;
    icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(icon.szTip, L"MouseSplit");
    tray_available_ = Shell_NotifyIconW(NIM_ADD, &icon) != FALSE;
    if (tray_available_) {
        icon.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &icon);
    }
}

void QtBridge::removeTray() noexcept {
    if (!tray_available_) return;
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = window_;
    icon.uID = tray_icon;
    Shell_NotifyIconW(NIM_DELETE, &icon);
    tray_available_ = false;
}

bool QtBridge::nativeEventFilter(const QByteArray&, void* message, qintptr* result) {
    const auto* native = static_cast<const MSG*>(message);
    if (native->hwnd != window_) return false;
    if (native->message == tray_message) {
        trayAction(native->lParam);
        *result = 0;
        return true;
    }
    if (taskbar_message_ && native->message == taskbar_message_) addTray();
    if (native->message == WM_QUERYENDSESSION) workspace_.request_stop();
    if (native->message == WM_DPICHANGED && !running()) QTimer::singleShot(0, this, &QtBridge::refresh);
    return false;
}

void QtBridge::trayAction(LPARAM event) {
    const auto kind = LOWORD(event);
    if (kind == NIN_SELECT || kind == NIN_KEYSELECT || kind == WM_LBUTTONDBLCLK) {
        ShowWindow(window_, SW_RESTORE);
        SetForegroundWindow(window_);
        return;
    }
    if (kind != WM_CONTEXTMENU && kind != WM_RBUTTONUP) return;
    const auto menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1, L"Abrir MouseSplit");
    AppendMenuW(menu, MF_STRING, 2, L"Restaurar entrada nativa");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 3, L"Sair");
    POINT location{};
    GetCursorPos(&location);
    SetForegroundWindow(window_);
    const auto selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        location.x, location.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (selected == 1) ShowWindow(window_, SW_RESTORE);
    else if (selected == 2) stopSession();
    else if (selected == 3) PostMessageW(window_, WM_CLOSE, 0, 0);
}
