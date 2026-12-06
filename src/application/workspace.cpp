#include "workspace.hpp"

#include <shellscalingapi.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace ms {
namespace {

std::wstring coordinates(Point point) {
    return std::to_wstring(point.x) + L", " + std::to_wstring(point.y);
}

std::wstring display_name(std::size_t number) {
    return L"Mouse " + std::to_wstring(number);
}

constexpr std::array<unsigned, 3> durations{3600, 10, 60};
constexpr std::array<RunMode, 3> modes{RunMode::observe, RunMode::suppression, RunMode::switched};
constexpr std::array<const wchar_t*, 3> mode_names{L"Observar", L"Supressão", L"Switched"};

} // namespace

Workspace::Workspace(HINSTANCE instance, bool temporary, std::filesystem::path test_preferences)
    : instance_(instance), temporary_(temporary), input_(instance),
      preferences_path_(std::move(test_preferences)) {}

Workspace::~Workspace() {
    close_labels();
    if (label_font_) DeleteObject(label_font_);
}

void Workspace::initialize() {
    refresh();
    if (temporary_ && preferences_path_.empty()) return;
    auto path = temporary_ ? preferences_path_ : preferences_file();
    auto preferences = load_preferences(path);
    preferences_ = std::move(preferences);
    preferences_path_ = std::move(path);
    sync_devices();
    if (!temporary_) auto_start_ = starts_with_windows();
}

void Workspace::refresh() {
    if (running()) return;
    close_labels();
    input_.start();
    input_.refresh();
    desktop_ = diagnose_desktop();
    sync_monitors();
    sync_devices();
    update_native_status();
}

void Workspace::sync_devices() {
    std::vector<WorkspaceDevice> devices;
    devices.reserve(inventory().size());
    const auto& saved = preferences_.profiles[preferences_.selected].devices;
    for (std::size_t index = 0; index < inventory().size(); ++index) {
        const auto& device = inventory()[index];
        const auto number = input_.device_numbers()[index];
        const auto previous = std::find_if(devices_.begin(), devices_.end(), [number](const auto& row) {
            return row.number == number;
        });
        auto& row = devices.emplace_back(previous == devices_.end() ? WorkspaceDevice{} : *previous);
        row.number = number;
        row.activity = (std::max)(row.activity, input_.activity_ms()[index]);
        row.preferences = {};
        row.assigned = false;
        row.access_ready = false;
        row.configured = false;
        row.allowed_monitors.clear();
        row.monitor = monitors().empty() ? -1 : static_cast<int>((number - 1) % monitors().size());
        if (const auto settings = saved.find(device.path); settings != saved.end()) {
            row.preferences = settings->second;
            row.configured = true;
            const auto target = std::find_if(monitors().begin(), monitors().end(), [&row](const Monitor& monitor) {
                return monitor_key(monitor) == row.preferences.monitor;
            });
            if (target != monitors().end()) {
                row.monitor = static_cast<int>(target - monitors().begin());
                row.assigned = true;
            }
        }
        if (row.preferences.access == MonitorAccess::all) {
            for (std::size_t monitor = 0; monitor < monitors().size(); ++monitor)
                row.allowed_monitors.push_back(static_cast<int>(monitor));
            // A missing old anchor cannot exclude a screen from an all-screen policy.
            row.assigned = !row.allowed_monitors.empty();
            row.access_ready = row.assigned;
        } else if (row.preferences.access == MonitorAccess::single) {
            if (row.assigned) row.allowed_monitors.push_back(row.monitor);
            row.access_ready = row.assigned;
        } else {
            for (const auto& key : row.preferences.allowed_monitors) {
                const auto target = std::find_if(monitors().begin(), monitors().end(), [&key](const Monitor& monitor) {
                    return monitor_key(monitor) == key;
                });
                if (target == monitors().end()) continue;
                const auto monitor_index = static_cast<int>(target - monitors().begin());
                if (std::find(row.allowed_monitors.begin(), row.allowed_monitors.end(), monitor_index) == row.allowed_monitors.end())
                    row.allowed_monitors.push_back(monitor_index);
            }
            // Intersect with connected screens. Never grant a screen outside the saved set.
            if (!row.allowed_monitors.empty() &&
                std::find(row.allowed_monitors.begin(), row.allowed_monitors.end(), row.monitor) == row.allowed_monitors.end())
                row.monitor = row.allowed_monitors.front();
            row.assigned = !row.allowed_monitors.empty();
            row.access_ready = row.assigned;
        }
    }
    devices_ = std::move(devices);
}

void Workspace::sync_monitors() {
    monitor_dpi_.clear();
    for (const auto& display : monitors()) {
        UINT x = 0, y = 0;
        const auto monitor = MonitorFromRect(&display.bounds, MONITOR_DEFAULTTONULL);
        monitor_dpi_.push_back(monitor && SUCCEEDED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y)) ? x : 0);
    }
}

void Workspace::update_native_status() {
    error_ = !input_.watching();
    status_ = error_ ? L"Detecção automática indisponível." : L"Detecção automática ativa";
}

void Workspace::report_error(std::wstring message) {
    error_ = true;
    status_ = std::move(message);
}

void Workspace::set_wakeup(std::function<void()> wakeup) {
    input_.set_wakeup(std::move(wakeup));
}

std::size_t Workspace::index_for(std::size_t number) const {
    const auto row = std::find_if(devices_.begin(), devices_.end(), [number](const auto& device) {
        return device.number == number;
    });
    if (row == devices_.end()) throw std::runtime_error("O mouse selecionado foi desconectado.");
    return static_cast<std::size_t>(row - devices_.begin());
}

void Workspace::save(Preferences preferences) {
    if (running()) throw std::runtime_error("Encerre a sessão para alterar as preferências.");
    if (!temporary_ && preferences_path_.empty()) {
        throw std::runtime_error("O arquivo de preferências está indisponível.");
    }
    if (!preferences_path_.empty()) save_preferences(preferences_path_, preferences);
    preferences_ = std::move(preferences);
    sync_devices();
}

void Workspace::assign(std::size_t number, int monitor) {
    const auto index = index_for(number);
    if (monitor < 0 || static_cast<std::size_t>(monitor) >= monitors().size()) {
        throw std::runtime_error("A tela selecionada foi desconectada.");
    }
    auto preferences = preferences_;
    auto& device = preferences.profiles[preferences.selected].devices[inventory()[index].path];
    device.monitor = monitor_key(monitors()[static_cast<std::size_t>(monitor)]);
    device.access = MonitorAccess::single;
    device.allowed_monitors.clear();
    save(std::move(preferences));
    devices_[index].seen = false;
    note(display_name(number) + L" → Tela " + std::to_wstring(monitor + 1));
    update_native_status();
}

void Workspace::save_device(std::size_t number, std::wstring name, DeviceTuning tuning,
                            bool show_name, MonitorAccess access, const std::vector<int>& allowed_monitors,
                            int preferred_monitor, const std::optional<CursorAppearance>& appearance) {
    if (name.size() > 80 || tuning.sensitivity_milli < 250 || tuning.sensitivity_milli > 4000 ||
        tuning.color > automatic_color) {
        throw std::runtime_error("Use um nome de até 80 caracteres e sensibilidade de 25% a 400%.");
    }
    auto preferences = preferences_;
    const auto row_index = index_for(number);
    auto& device = preferences.profiles[preferences.selected].devices[inventory()[row_index].path];
    device.name = std::move(name);
    device.tuning = tuning;
    device.show_name = show_name;
    if (appearance) device.appearance = *appearance;
    device.access = access;
    device.allowed_monitors.clear();
    if (access == MonitorAccess::single && preferred_monitor >= 0) {
        if (static_cast<std::size_t>(preferred_monitor) >= monitors().size())
            throw std::runtime_error("A tela selecionada foi desconectada.");
        device.monitor = monitor_key(monitors()[static_cast<std::size_t>(preferred_monitor)]);
    }
    if (access == MonitorAccess::selected) {
        if (allowed_monitors.empty() || allowed_monitors.size() > monitors().size())
            throw std::runtime_error("Selecione pelo menos uma tela permitida.");
        for (int index : allowed_monitors) {
            if (index < 0 || static_cast<std::size_t>(index) >= monitors().size())
                throw std::runtime_error("Uma tela permitida foi desconectada.");
            const auto key = monitor_key(monitors()[static_cast<std::size_t>(index)]);
            if (std::find(device.allowed_monitors.begin(), device.allowed_monitors.end(), key) == device.allowed_monitors.end())
                device.allowed_monitors.push_back(key);
        }
        if (std::find(device.allowed_monitors.begin(), device.allowed_monitors.end(), device.monitor) == device.allowed_monitors.end())
            device.monitor = device.allowed_monitors.front();
    } else if (device.monitor.empty() && !monitors().empty()) {
        const auto suggested = devices_[row_index].monitor;
        device.monitor = monitor_key(monitors()[suggested >= 0 ? static_cast<std::size_t>(suggested) : 0]);
    }
    save(std::move(preferences));
    update_native_status();
}

void Workspace::reset_appearance(std::size_t number) {
    const auto index = index_for(number);
    auto preferences = preferences_;
    auto& device = preferences.profiles[preferences.selected].devices[inventory()[index].path];
    device.appearance = {};
    device.show_name = false;
    device.tuning.color = automatic_color;
    save(std::move(preferences));
    update_native_status();
}

void Workspace::select_profile(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= preferences_.profiles.size()) return;
    auto preferences = preferences_;
    preferences.selected = static_cast<std::size_t>(index);
    save(std::move(preferences));
}

void Workspace::add_profile(std::wstring name) {
    if (preferences_.profiles.size() >= 32 || name.size() > 80) {
        throw std::runtime_error("Use um nome de até 80 caracteres. O limite é de 32 perfis.");
    }
    auto preferences = preferences_;
    if (name.empty()) name = L"Perfil " + std::to_wstring(preferences.profiles.size() + 1);
    preferences.profiles.push_back({std::move(name), {}});
    preferences.selected = preferences.profiles.size() - 1;
    save(std::move(preferences));
}

void Workspace::rename_profile(std::wstring name) {
    if (name.empty() || name.size() > 80) throw std::runtime_error("Use um nome de até 80 caracteres.");
    auto preferences = preferences_;
    preferences.profiles[preferences.selected].name = std::move(name);
    save(std::move(preferences));
}

void Workspace::delete_profile() {
    if (preferences_.profiles.size() <= 1) return;
    auto preferences = preferences_;
    preferences.profiles.erase(preferences.profiles.begin() + static_cast<std::ptrdiff_t>(preferences.selected));
    preferences.selected = (std::min)(preferences.selected, preferences.profiles.size() - 1);
    save(std::move(preferences));
}

void Workspace::set_theme(Theme theme) {
    auto preferences = preferences_;
    preferences.theme = theme;
    save(std::move(preferences));
}

void Workspace::set_auto_start(bool enabled) {
    if (running()) throw std::runtime_error("Encerre a sessão para alterar as preferências.");
    if (!temporary_) set_start_with_windows(enabled);
    auto_start_ = enabled;
}

bool Workspace::start_session(int mode) {
    if (running() || mode < 0 || static_cast<std::size_t>(mode) >= modes.size()) return false;
    if (devices_.empty() || monitors().empty()) return false;
    const auto index = static_cast<std::size_t>(mode);
    const auto unmapped = std::find_if(devices_.begin(), devices_.end(), [](const auto& row) {
        return !row.access_ready;
    });
    if (unmapped != devices_.end()) {
        report_error(L"Verifique as telas permitidas do " + display_name(unmapped->number) + L". Uma tela pode estar desconectada.");
        return false;
    }
    if (modes[index] != RunMode::observe) {
        desktop_ = diagnose_desktop();
        if (!desktop_.ready) throw std::runtime_error("Ativação recusada. Consulte Desktop de entrada no diagnóstico.");
        if (devices_.size() < 2) throw std::runtime_error("Conecte pelo menos dois mouses físicos.");
    }
    close_labels();
    visual_submissions_ = 0;
    mean_overlay_ms_ = 0;
    peak_overlay_ms_ = 0;
    peak_send_ms_ = 0;
    RunConfig config{modes[index], temporary_ ? 3u : durations[index], inventory(), monitors(), {}, {}};
    for (const auto& row : devices_) {
        config.mapping.push_back(static_cast<std::size_t>(row.monitor));
        std::vector<std::size_t> allowed;
        for (int monitor : row.allowed_monitors) allowed.push_back(static_cast<std::size_t>(monitor));
        config.allowed_monitors.push_back(std::move(allowed));
        config.identities.push_back({row.preferences.name.empty() ? display_name(row.number) : row.preferences.name,
                                     row.preferences.show_name, row.preferences.appearance});
        auto tuning = row.preferences.tuning;
        tuning.color = cursor_color(row.number - 1, tuning.color);
        config.tuning.push_back(tuning);
        const auto access = row.preferences.access == MonitorAccess::all ? L"todas as telas" :
            row.preferences.access == MonitorAccess::selected ?
                std::to_wstring(row.allowed_monitors.size()) + L" telas permitidas" :
                L"Tela " + std::to_wstring(row.monitor + 1);
        note(display_name(row.number) + L" → " + access);
    }
    note(std::wstring(L"Modo solicitado · ") + mode_names[index]);
    input_.begin_session(std::move(config));
    if (!running()) throw std::runtime_error("Não foi possível iniciar a captura.");
    for (auto& row : devices_) row.seen = false;
    last_hooks_ = {};
    started_ = false;
    mode_ = modes[index];
    error_ = false;
    status_ = L"Preparando a sessão…";
    return true;
}

void Workspace::request_stop() {
    if (!running()) return;
    input_.request_stop();
    status_ = L"Restaurando a entrada…";
}

void Workspace::identify_monitors() {
    if (running()) return;
    close_labels();
    for (std::size_t index = 0; index < monitors().size(); ++index) {
        const auto& bounds = monitors()[index].bounds;
        const int dpi = monitor_dpi_[index] ? static_cast<int>(monitor_dpi_[index]) : 96;
        const int width = (std::min)(static_cast<int>(bounds.right - bounds.left), MulDiv(244, dpi, 96));
        const int height = (std::min)(static_cast<int>(bounds.bottom - bounds.top), MulDiv(96, dpi, 96));
        const auto title = L"Tela " + std::to_wstring(index + 1);
        const HWND label = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                                          WS_EX_LAYERED | WS_EX_TRANSPARENT,
            L"STATIC", title.c_str(), WS_POPUP | WS_BORDER | SS_CENTER | SS_CENTERIMAGE,
            bounds.left + (bounds.right - bounds.left - width) / 2,
            bounds.top + (bounds.bottom - bounds.top - height) / 2,
            width, height, nullptr, nullptr, instance_, nullptr);
        if (!label) {
            close_labels();
            throw std::runtime_error("Não foi possível identificar as telas.");
        }
        labels_.push_back(label);
        if (!label_font_) {
            label_font_ = CreateFontW(-MulDiv(36, dpi, 96), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        }
        if (label_font_) SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(label_font_), FALSE);
        SetLayeredWindowAttributes(label, 0, 235, LWA_ALPHA);
        ShowWindow(label, SW_SHOWNOACTIVATE);
    }
}

void Workspace::close_labels() noexcept {
    for (const auto label : labels_) DestroyWindow(label);
    labels_.clear();
}

void Workspace::note(std::wstring message) {
    RunEvent event;
    event.kind = EventKind::step_marker;
    event.time_ms = GetTickCount64();
    event.message = std::move(message);
    input_.log().add(std::move(event));
}

void Workspace::apply(const RunEvent& event) {
    if (event.kind == EventKind::started) {
        started_ = true;
        started_at_ = GetTickCount64();
        native_known_ = false;
        status_ = mode_ == RunMode::observe ? L"Observação ativa" : L"Ensaio ativo";
    } else if (event.kind == EventKind::mapped_position) {
        totals_.submitted += event.submitted;
        if (event.device < devices_.size()) {
            auto& row = devices_[event.device];
            row.position = event.position;
            row.seen = true;
        }
    } else if (event.kind == EventKind::error) {
        report_error(event.message);
    } else if (event.kind == EventKind::hooks || event.kind == EventKind::stopped) {
        const auto increment = [this](std::uint64_t Counts::*field, std::uint64_t value) {
            auto& last = last_hooks_.*field;
            if (value >= last) totals_.*field += value - last;
            last = value;
        };
        increment(&Counts::blocked, event.blocked);
        increment(&Counts::blocked_movement, event.blocked_movement);
        increment(&Counts::blocked_button, event.blocked_button);
        increment(&Counts::blocked_wheel, event.blocked_wheel);
        increment(&Counts::acknowledged, event.acknowledged);
        peak_overlay_ms_ = (std::max)(peak_overlay_ms_, event.peak_overlay_ms);
        peak_send_ms_ = (std::max)(peak_send_ms_, event.peak_send_ms);
        visual_submissions_ = (std::max)(visual_submissions_, event.visual_submissions);
        mean_overlay_ms_ = event.mean_overlay_ms;
    } else if (event.kind == EventKind::packet) {
        const bool moved = event.raw_movement || event.frame.moved;
        const bool button = (event.frame.down | event.frame.up) != 0;
        const bool wheel = event.frame.wheel != 0 || event.frame.horizontal_wheel != 0;
        ++totals_.raw;
        totals_.movement += moved;
        totals_.button += button;
        totals_.wheel += wheel;
        totals_.submitted += event.submitted;
        totals_.discarded += event.disposition == Disposition::discarded;
        if (event.device >= devices_.size()) return;
        auto& row = devices_[event.device];
        row.seen = true;
        row.position = event.position;
        row.movements += moved;
        row.buttons += button;
        row.wheels += wheel;
        if (moved || button || wheel) row.activity = event.time_ms;
    }
}

bool Workspace::consume() {
    const auto snapshot = input_.log().read(sequence_);
    if (snapshot.next == sequence_) return false;
    if (snapshot.first > sequence_) {
        count_gap_ = true;
        events_.emplace_back(L"Contagem parcial. O log excedeu a janela de retenção.");
    }
    sequence_ = snapshot.next;
    std::vector<const RunEvent*> recent;
    for (const auto& event : snapshot.events) {
        apply(event);
        if (event.kind != EventKind::hooks && event.kind != EventKind::native_position &&
            event.kind != EventKind::mapped_position) recent.push_back(&event);
    }
    const auto skipped = recent.size() > 20 ? recent.size() - 20 : 0;
    if (skipped) events_.push_back(std::to_wstring(skipped) + L" eventos adicionais no CSV");
    for (std::size_t index = skipped; index < recent.size(); ++index) {
        events_.push_back(describe_event(*recent[index]));
    }
    if (events_.size() > 120) events_.erase(events_.begin(), events_.end() - 120);
    return true;
}

bool Workspace::sample_native() {
    POINT point{};
    const bool available = GetCursorPos(&point) != FALSE;
    if (available == native_known_ &&
        (!available || (point.x == native_position_.x && point.y == native_position_.y))) return false;
    native_known_ = available;
    if (available) {
        native_position_ = {point.x, point.y};
        if (running()) {
            RunEvent event;
            event.kind = EventKind::native_position;
            event.time_ms = GetTickCount64();
            event.position = native_position_;
            input_.log().add(std::move(event));
        }
    }
    return true;
}

WorkspaceUpdate Workspace::advance(bool diagnostics_visible) {
    WorkspaceUpdate changed;
    try {
        input_.poll();
    } catch (...) {
        poll_failed_ = true;
        throw;
    }
    if (std::exchange(poll_failed_, false) && !running()) update_native_status();
    if (consume()) changed.devices = changed.diagnostics = true;
    const bool finished = input_.take_session_finished();
    const bool inventory_changed = input_.take_inventory_changed();
    const bool activity_changed = input_.take_activity_changed();
    if (inventory_changed || finished) {
        close_labels();
        desktop_ = diagnose_desktop();
        sync_monitors();
        sync_devices();
        changed.devices = changed.monitors = changed.diagnostics = true;
    } else if (activity_changed) {
        for (std::size_t index = 0; index < devices_.size(); ++index) {
            devices_[index].activity = (std::max)(devices_[index].activity, input_.activity_ms()[index]);
        }
        changed.devices = true;
    }
    if (finished && !error_) {
        update_native_status();
        if (input_.session_outcome() != 0) report_error(L"Sessão interrompida. Consulte o diagnóstico.");
    }
    if (running() && started_ && mode_ != RunMode::observe && !error_ && status_ != L"Restaurando a entrada…") {
        const auto limit = mode_ == RunMode::suppression ? 10u : 60u;
        const auto elapsed = (GetTickCount64() - started_at_) / 1000;
        status_ = L"Ensaio ativo · " + std::to_wstring(elapsed < limit ? limit - elapsed : 0) + L" s";
    }
    if ((diagnostics_visible || running()) && sample_native()) changed.diagnostics = true;
    return changed;
}

std::wstring Workspace::count_summary(const Counts& baseline) const {
    return L"Raw " + std::to_wstring(totals_.raw - baseline.raw) +
           L" · mov " + std::to_wstring(totals_.movement - baseline.movement) +
           L" · cliques " + std::to_wstring(totals_.button - baseline.button) +
           L" · roda " + std::to_wstring(totals_.wheel - baseline.wheel) +
           L" · bloqueados " + std::to_wstring(totals_.blocked - baseline.blocked) +
           L" · enviados " + std::to_wstring(totals_.submitted - baseline.submitted) +
           L" · confirmados " + std::to_wstring(totals_.acknowledged - baseline.acknowledged) +
           L" · descartados " + std::to_wstring(totals_.discarded - baseline.discarded);
}

std::wstring Workspace::metrics() const {
    return L"Cursor nativo " + (native_known_ ? coordinates(native_position_) : L"indisponível") +
           L"\n" + count_summary({}) + (count_gap_ ? L" · contagem parcial" : L"") +
           L"\nHook · mov " + std::to_wstring(totals_.blocked_movement) +
           L" · cliques " + std::to_wstring(totals_.blocked_button) +
           L" · roda " + std::to_wstring(totals_.blocked_wheel) +
           L"\nPicos · overlay " + std::to_wstring(peak_overlay_ms_).substr(0, 6) +
           L" ms · envio " + std::to_wstring(peak_send_ms_).substr(0, 6) + L" ms" +
           L"\nOverlay · envios " + std::to_wstring(visual_submissions_) +
           L" · média " + std::to_wstring(mean_overlay_ms_).substr(0, 6) + L" ms";
}

bool Workspace::valid_step(int index) noexcept {
    return index >= 0 && static_cast<std::size_t>(index) < diagnostic_steps.size();
}

std::wstring Workspace::result(int step) const {
    if (!valid_step(step)) return {};
    const auto& current = steps_[static_cast<std::size_t>(step)];
    if (current.started) return L"Em teste\n" + count_summary(current.baseline);
    return current.verdict.empty() ? L"Marque o início para registrar o resultado." : current.verdict;
}

void Workspace::begin_step(int step) {
    if (!valid_step(step)) return;
    consume();
    steps_[static_cast<std::size_t>(step)] = {totals_, {}, true};
    note(std::wstring(L"Início · ") + diagnostic_steps[static_cast<std::size_t>(step)].title);
}

void Workspace::set_verdict(int step, const std::wstring& verdict) {
    if (!valid_step(step) || (verdict != L"Aprovado" && verdict != L"Reprovado" && verdict != L"Bloqueado")) return;
    consume();
    auto& current = steps_[static_cast<std::size_t>(step)];
    if (!current.started) return;
    const auto summary = count_summary(current.baseline);
    current.verdict = verdict + L" (operador)\n" + summary;
    current.started = false;
    note(std::wstring(diagnostic_steps[static_cast<std::size_t>(step)].title) + L" · " + verdict + L" · " + summary);
}

void Workspace::export_csv(const std::filesystem::path& path) {
    if (running()) throw std::runtime_error("Encerre a sessão antes de exportar o diagnóstico.");
    export_diagnostic_csv(path, input_.log().read(0));
}

} // namespace ms
