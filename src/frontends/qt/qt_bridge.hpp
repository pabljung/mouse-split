#pragma once

#include "application/workspace.hpp"

#include <QAbstractListModel>
#include <QAbstractNativeEventFilter>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

class QWindow;

class DeviceList final : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QVariantMap at(int index) const;
    bool replace(QList<QVariantMap> rows);

private:
    QList<QVariantMap> rows_;
};

class QtBridge final : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("O controlador é fornecido pelo aplicativo")
    Q_PROPERTY(QAbstractItemModel* devices READ devices CONSTANT)
    Q_PROPERTY(int deviceCount READ deviceCount NOTIFY devicesChanged)
    Q_PROPERTY(int deviceRevision READ deviceRevision NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY monitorsChanged)
    Q_PROPERTY(QStringList profiles READ profiles NOTIFY preferencesChanged)
    Q_PROPERTY(int profileIndex READ profileIndex NOTIFY preferencesChanged)
    Q_PROPERTY(int theme READ theme NOTIFY preferencesChanged)
    Q_PROPERTY(bool dark READ dark NOTIFY themeChanged)
    Q_PROPERTY(bool autoStart READ autoStart NOTIFY preferencesChanged)
    Q_PROPERTY(bool running READ running NOTIFY sessionChanged)
    Q_PROPERTY(QString status READ status NOTIFY sessionChanged)
    Q_PROPERTY(bool error READ error NOTIFY sessionChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString desktop READ desktop NOTIFY diagnosticsChanged)
    Q_PROPERTY(QString metrics READ metrics NOTIFY diagnosticsChanged)
    Q_PROPERTY(QStringList events READ events NOTIFY diagnosticsChanged)
    Q_PROPERTY(QStringList steps READ steps CONSTANT)
    Q_PROPERTY(int stepIndex READ stepIndex NOTIFY diagnosticsChanged)
    Q_PROPERTY(QString stepInstructions READ stepInstructions NOTIFY diagnosticsChanged)
    Q_PROPERTY(QString stepResult READ stepResult NOTIFY diagnosticsChanged)

public:
    explicit QtBridge(bool smoke, const std::filesystem::path& test_preferences = {});
    ~QtBridge() override;
    void attach(QWindow* window);
    void shutdown();
    bool sessionStarted() const noexcept { return workspace_.session_started(); }
    int sessionOutcome() const noexcept { return workspace_.session_outcome(); }

    QAbstractItemModel* devices() { return &devices_; }
    int deviceCount() const { return devices_.rowCount(); }
    int deviceRevision() const noexcept { return device_revision_; }
    QVariantList monitors() const { return monitors_; }
    QStringList profiles() const;
    int profileIndex() const;
    int theme() const;
    bool dark() const;
    bool autoStart() const { return workspace_.auto_start(); }
    bool running() const { return workspace_.running(); }
    QString status() const;
    bool error() const { return workspace_.failed(); }
    bool busy() const { return command_active_ || (running() && (stopping_ || !sessionStarted())); }
    QString desktop() const;
    QString metrics() const;
    QStringList events() const;
    QStringList steps() const;
    int stepIndex() const noexcept { return step_index_; }
    QString stepInstructions() const;
    QString stepResult() const;

    Q_INVOKABLE QVariantMap deviceAt(int index) const { return devices_.at(index); }
    Q_INVOKABLE void assign(const QString& deviceId, int monitorIndex);
    Q_INVOKABLE void identifyMonitors();
    Q_INVOKABLE void startSession(int mode);
    Q_INVOKABLE void stopSession();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool saveDevice(const QString& deviceId, const QString& name, int sensitivity,
                                bool swapButtons, const QString& customColor, bool showName,
                                int accessMode, const QVariantList& allowedMonitors,
                                int preferredMonitor = -1, const QVariantMap& appearance = {});
    Q_INVOKABLE bool resetAppearance(const QString& deviceId);
    Q_INVOKABLE void selectProfile(int index);
    Q_INVOKABLE void addProfile(const QString& name);
    Q_INVOKABLE void renameProfile(const QString& name);
    Q_INVOKABLE void deleteProfile();
    Q_INVOKABLE void setTheme(int index);
    Q_INVOKABLE void setAutoStart(bool enabled);
    Q_INVOKABLE QString chooseColor(const QString& initial);
    Q_INVOKABLE void selectStep(int index);
    Q_INVOKABLE void beginStep();
    Q_INVOKABLE void setVerdict(const QString& verdict);
    Q_INVOKABLE void exportCsv();
    Q_INVOKABLE void setDiagnosticsVisible(bool visible);

signals:
    void devicesChanged();
    void monitorsChanged();
    void preferencesChanged();
    void themeChanged();
    void sessionChanged();
    void diagnosticsChanged();
    void busyChanged();
    void toast(const QString& kind, const QString& title, const QString& message);

private:
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;
    void addTray();
    void removeTray() noexcept;
    void trayAction(LPARAM event);
    void schedule();
    void tick();
    void publishDevices(bool check_connections = false);
    void publishMonitors();
    void publishSession();
    void publishBusy();
    bool runCommand(const std::function<void()>& command, bool preferences = false,
                    const QString& success_message = {});

    ms::Workspace workspace_;
    DeviceList devices_;
    QVariantList monitors_;
    QTimer update_timer_, expiry_timer_, label_timer_;
    HWND window_ = nullptr;
    UINT taskbar_message_ = 0;
    int device_revision_ = 0;
    int step_index_ = 0;
    int retry_attempt_ = 0;
    QString last_status_;
    QHash<QString, QString> connected_devices_;
    bool last_running_ = false;
    bool last_started_ = false;
    bool last_busy_ = false;
    bool command_active_ = false;
    bool stopping_ = false;
    bool connections_initialized_ = false;
    bool last_error_ = false;
    bool diagnostics_visible_ = false;
    bool tray_available_ = false;
    bool smoke_ = false;
};
