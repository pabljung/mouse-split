#pragma once

#include "controller.hpp"
#include "diagnostic_steps.hpp"
#include "platform/win32/preferences.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ms {

struct WorkspaceDevice {
    std::size_t number = 0;
    int monitor = -1;
    bool assigned = false;
    bool access_ready = false;
    bool configured = false;
    std::vector<int> allowed_monitors;
    DevicePreferences preferences;
    std::uint64_t activity = 0;
    bool seen = false;
    Point position{};
    std::uint64_t movements = 0, buttons = 0, wheels = 0;
};

struct WorkspaceUpdate {
    bool devices = false;
    bool monitors = false;
    bool diagnostics = false;
};

class Workspace {
public:
    explicit Workspace(HINSTANCE instance, bool temporary = false,
                       std::filesystem::path test_preferences = {});
    ~Workspace();
    void initialize();
    void refresh();
    WorkspaceUpdate advance(bool diagnostics_visible);
    bool start_session(int mode);
    void request_stop();
    void assign(std::size_t number, int monitor);
    void save_device(std::size_t number, std::wstring name, DeviceTuning tuning,
                     bool show_name, MonitorAccess access, const std::vector<int>& allowed_monitors,
                     int preferred_monitor = -1,
                     const std::optional<CursorAppearance>& appearance = std::nullopt);
    void reset_appearance(std::size_t number);
    void select_profile(int index);
    void add_profile(std::wstring name);
    void rename_profile(std::wstring name);
    void delete_profile();
    void set_theme(Theme theme);
    void set_auto_start(bool enabled);
    void identify_monitors();
    void close_labels() noexcept;
    void begin_step(int step);
    void set_verdict(int step, const std::wstring& verdict);
    void export_csv(const std::filesystem::path& path);

    const std::vector<WorkspaceDevice>& devices() const noexcept { return devices_; }
    const std::vector<Device>& inventory() const noexcept { return input_.devices(); }
    const std::vector<Monitor>& monitors() const noexcept { return input_.monitors(); }
    const std::vector<unsigned>& monitor_dpi() const noexcept { return monitor_dpi_; }
    const Preferences& preferences() const noexcept { return preferences_; }
    const std::wstring& status() const noexcept { return status_; }
    const DesktopStatus& desktop() const noexcept { return desktop_; }
    const std::vector<std::wstring>& events() const noexcept { return events_; }
    bool running() const noexcept { return input_.session_running(); }
    bool failed() const noexcept { return error_; }
    bool auto_start() const noexcept { return auto_start_; }
    std::wstring metrics() const;
    std::wstring result(int step) const;
    void report_error(std::wstring message);
    bool session_started() const noexcept { return started_; }
    int session_outcome() const noexcept { return input_.session_outcome(); }
    void set_wakeup(std::function<void()> wakeup);

private:
    struct Counts {
        std::uint64_t raw = 0, movement = 0, button = 0, wheel = 0;
        std::uint64_t discarded = 0, submitted = 0, blocked = 0, acknowledged = 0;
        std::uint64_t blocked_movement = 0, blocked_button = 0, blocked_wheel = 0;
    };
    struct StepResult {
        Counts baseline;
        std::wstring verdict;
        bool started = false;
    };

    void sync_devices();
    void note(std::wstring message);
    void save(Preferences preferences);
    void sync_monitors();
    void update_native_status();
    bool consume();
    void apply(const RunEvent& event);
    bool sample_native();
    std::size_t index_for(std::size_t number) const;
    std::wstring count_summary(const Counts& baseline) const;
    static bool valid_step(int index) noexcept;

    HINSTANCE instance_;
    bool temporary_;
    InputController input_;
    Preferences preferences_;
    std::filesystem::path preferences_path_;
    std::vector<WorkspaceDevice> devices_;
    std::vector<unsigned> monitor_dpi_;
    std::vector<HWND> labels_;
    HFONT label_font_ = nullptr;
    DesktopStatus desktop_;
    std::wstring status_;
    bool error_ = false;
    bool poll_failed_ = false;
    bool auto_start_ = false;
    bool started_ = false;
    RunMode mode_ = RunMode::observe;
    std::uint64_t started_at_ = 0;
    std::uint64_t sequence_ = 0;
    std::vector<std::wstring> events_;
    Counts totals_, last_hooks_;
    std::array<StepResult, diagnostic_steps.size()> steps_{};
    Point native_position_{};
    bool native_known_ = false;
    bool count_gap_ = false;
    double peak_overlay_ms_ = 0, peak_send_ms_ = 0;
    double mean_overlay_ms_ = 0;
    std::uint64_t visual_submissions_ = 0;
};

} // namespace ms
