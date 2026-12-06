#include "application/diagnostic_log.hpp"
#include "application/diagnostic_steps.hpp"
#include "application/controller.hpp"
#include "platform/win32/interceptor.hpp"
#include "platform/win32/preferences.hpp"
#include "platform/win32/session.hpp"
#include "ui_style.hpp"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

using namespace ms;

constexpr wchar_t app_class[] = L"MouseSplit.Diagnostic";
constexpr wchar_t map_class[] = L"MouseSplit.MonitorMap";
constexpr UINT_PTR ui_timer = 1;
constexpr int poll_ms = 100;
constexpr UINT tray_message = WM_APP + 20;
constexpr UINT_PTR tray_icon_id = 1;
constexpr std::array<const wchar_t*, 3> mode_names{L"Observar", L"Supressão (10 s)", L"Switched (60 s)"};
constexpr std::array<RunMode, 3> modes{RunMode::observe, RunMode::suppression, RunMode::switched};
constexpr std::array<unsigned, 3> durations{3600, 10, 60};

enum Control : int {
    refresh_id = 100, identify_id, mode_id, start_id, stop_id, mice_id, target_id, assign_id,
    steps_id, begin_id, pass_id, fail_id, blocked_id, export_id,
    profile_id, add_profile_id, device_name_id, sensitivity_id, swap_id, color_id,
    save_device_id, theme_id, startup_id, profile_name_id, rename_profile_id,
    delete_profile_id, overview_page_id, settings_page_id, diagnostics_page_id, settings_mouse_id, quick_id
};

enum class Page { overview, settings, diagnostics };

struct MouseRow {
    std::size_t number = 0;
    std::size_t monitor = 0;
    bool assigned = false;
    bool seen = false;
    Point position{};
    std::uint64_t movements = 0;
    std::uint64_t buttons = 0;
    std::uint64_t wheels = 0;
    std::uint64_t active_at = 0;
};

struct Counts {
    std::uint64_t raw = 0;
    std::uint64_t movement = 0;
    std::uint64_t click = 0;
    std::uint64_t wheel = 0;
    std::uint64_t discard = 0;
    std::uint64_t submitted = 0;
    std::uint64_t blocked = 0;
    std::uint64_t blocked_movement = 0;
    std::uint64_t blocked_button = 0;
    std::uint64_t blocked_wheel = 0;
    std::uint64_t ack = 0;
};

std::wstring count_summary(const Counts& total, const Counts& baseline) {
    return L"Raw " + std::to_wstring(total.raw - baseline.raw) + L" · mov " +
           std::to_wstring(total.movement - baseline.movement) + L" · bot " +
           std::to_wstring(total.click - baseline.click) + L" · roda " +
           std::to_wstring(total.wheel - baseline.wheel) + L" · bloqueios " +
           std::to_wstring(total.blocked - baseline.blocked) + L" · envios " +
           std::to_wstring(total.submitted - baseline.submitted) + L" · ecos " +
           std::to_wstring(total.ack - baseline.ack) + L" · descartes " +
           std::to_wstring(total.discard - baseline.discard);
}

std::wstring coordinates(Point point) {
    return std::to_wstring(point.x) + L", " + std::to_wstring(point.y);
}

[[noreturn]] void ui_error(const char* function) {
    const auto error = GetLastError();
    throw std::system_error(static_cast<int>(error ? error : ERROR_GEN_FAILURE),
                            std::system_category(), function);
}

class DiagnosticWindow {
public:
    explicit DiagnosticWindow(HINSTANCE instance, bool smoke)
        : instance_(instance), smoke_(smoke), controller_(instance) {}

    ~DiagnosticWindow() {
        stop_ = true;
        if (worker_.joinable()) {
            worker_.join();
        }
        watch_mice(false);
        close_labels();
        if (font_) {
            DeleteObject(font_);
        }
        if (label_font_) {
            DeleteObject(label_font_);
        }
        if (section_font_) DeleteObject(section_font_);
        if (heading_font_) DeleteObject(heading_font_);
        if (detail_font_) DeleteObject(detail_font_);
        if (row_images_) ImageList_Destroy(row_images_);
        if (theme_brush_) {
            DeleteObject(theme_brush_);
        }
        if (input_brush_) {
            DeleteObject(input_brush_);
        }
        if (panel_brush_) DeleteObject(panel_brush_);
    }

    int run(int show) {
        INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
        if (!InitCommonControlsEx(&controls)) {
            ui_error("InitCommonControlsEx");
        }
        WNDCLASSW window_class{};
        window_class.hInstance = instance_;
        window_class.lpszClassName = app_class;
        window_class.lpfnWndProc = window_proc;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        if (!RegisterClassW(&window_class)) {
            ui_error("RegisterClassW");
        }
        WNDCLASSW map_window_class{};
        map_window_class.hInstance = instance_;
        map_window_class.lpszClassName = map_class;
        map_window_class.lpfnWndProc = map_proc;
        map_window_class.hCursor = LoadCursorW(nullptr, IDC_HAND);
        if (!RegisterClassW(&map_window_class) &&
            GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            ui_error("RegisterClassW (monitor map)");
        }
        window_ = CreateWindowExW(WS_EX_CONTROLPARENT, app_class, L"MouseSplit",
                                  WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 1160, 788,
                                  nullptr, nullptr, instance_, this);
        if (!window_) {
            ui_error("CreateWindowExW");
        }
        dpi_ = GetDpiForWindow(window_);
        create_controls();
        if (!smoke_) {
            try {
                preferences_path_ = preferences_file();
                preferences_ = load_preferences(preferences_path_);
                preferences_available_ = true;
            } catch (const std::exception& exception) {
                preferences_status_ = L"Não foi possível carregar as preferências: " +
                    std::wstring(exception.what(), exception.what() + std::strlen(exception.what()));
            }
        }
        populate_profiles();
        apply_theme();
        watch_mice(true);
        native_status();
        refresh();
        if (!preferences_status_.empty()) {
            SetWindowTextW(status_, preferences_status_.c_str());
        }
        update_step();
        fit_window();
        layout();
        if (smoke_) {
            smoke_checks();
        }
        if (!SetTimer(window_, ui_timer, poll_ms, nullptr)) {
            ui_error("SetTimer");
        }
        taskbar_created_ = RegisterWindowMessageW(L"TaskbarCreated");
        add_tray();
        if (smoke_) {
            smoke_until_ = GetTickCount64() + 5000;
            if (!devices_.empty() && !monitors_.empty()) {
                assign();
                identify();
                begin_step();
                start_session(0);
            } else {
                return 0; // Layout still exercised when there is no test inventory.
            }
        } else {
            ShowWindow(window_, show == SW_HIDE ? SW_SHOWNORMAL : show);
            SetFocus(devices_.empty() ? navigation_.front() : mice_);
        }

        MSG message{};
        BOOL status;
        while ((status = GetMessageW(&message, nullptr, 0, 0)) > 0) {
            if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE) {
                if (scrolling_) {
                    scrolling_ = false;
                    ReleaseCapture();
                } else if (dragging_mouse_ >= 0) {
                    cancel_drag();
                } else {
                    restore();
                }
                continue;
            }
            if (!IsDialogMessageW(window_, &message)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        return status < 0 ? 1 : static_cast<int>(message.wParam);
    }

private:
    HWND child(const wchar_t* type, const wchar_t* text, DWORD style, int id = 0,
               DWORD extended = 0) {
        const auto menu = reinterpret_cast<HMENU>(static_cast<INT_PTR>(id));
        const HWND control = CreateWindowExW(extended, type, text, WS_CHILD | WS_VISIBLE | style,
                                             0, 0, 0, 0, window_, menu, instance_,
                                             std::wcscmp(type, map_class) == 0 ? this : nullptr);
        if (!control) {
            ui_error("CreateWindowExW (control)");
        }
        children_.push_back(control);
        return control;
    }

    HWND button(const wchar_t* title, int id) {
        return child(L"BUTTON", title, WS_TABSTOP | BS_OWNERDRAW, id);
    }

    HWND list(int id = 0) {
        const HWND control = child(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL |
            LVS_SHOWSELALWAYS | LVS_NOCOLUMNHEADER | LVS_OWNERDRAWFIXED | LVS_SHAREIMAGELISTS, id);
        ListView_SetExtendedListViewStyle(control, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                                   LVS_EX_LABELTIP | LVS_EX_INFOTIP);
        return control;
    }

    HWND combo(int id) {
        const auto control = child(L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL |
            CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, id);
        SetWindowSubclass(control, field_proc, 1, reinterpret_cast<DWORD_PTR>(this));
        return control;
    }

    HWND checkbox(const wchar_t* title, int id) {
        const auto control = child(L"BUTTON", title, WS_TABSTOP | BS_AUTOCHECKBOX, id);
        SetWindowSubclass(control, field_proc, 2, reinterpret_cast<DWORD_PTR>(this));
        return control;
    }

    void create_controls() {
        navigation_[0] = button(L"Visão geral", overview_page_id);
        navigation_[1] = button(L"Configurações", settings_page_id);
        navigation_[2] = button(L"Diagnóstico", diagnostics_page_id);
        status_ = child(L"STATIC", L"", SS_LEFT);
        desktop_ = child(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
                         WS_TABSTOP);
        refresh_ = button(L"&Atualizar", refresh_id);
        identify_ = button(L"&Identificar telas", identify_id);
        mode_ = combo(mode_id);
        for (const auto* name : mode_names) {
            SendMessageW(mode_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
        }
        SendMessageW(mode_, CB_SETCURSEL, 0, 0);
        start_ = button(L"I&niciar teste", start_id);
        quick_ = button(L"Mostrar cursores", quick_id);
        stop_button_ = button(L"&Restaurar entrada", stop_id);
        mice_ = list(mice_id);
        map_ = child(map_class, L"", WS_TABSTOP);
        screens_ = list();
        target_ = combo(target_id);
        assign_ = button(L"Associar à tela", assign_id);
        native_ = child(L"STATIC", L"Cursor nativo e contadores de entrada", SS_LEFT);
        steps_ = combo(steps_id);
        for (std::size_t index = 0; index < diagnostic_steps.size(); ++index) {
            const auto label = std::to_wstring(index + 1) + L". " + diagnostic_steps[index].title;
            SendMessageW(steps_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        }
        SendMessageW(steps_, CB_SETCURSEL, 0, 0);
        instructions_ = child(L"EDIT", L"", ES_MULTILINE | ES_READONLY | WS_TABSTOP,
                               0);
        begin_ = button(L"Marcar início", begin_id);
        pass_ = button(L"Aprovado", pass_id);
        fail_ = button(L"Reprovado", fail_id);
        blocked_ = button(L"Bloqueado", blocked_id);
        result_ = child(L"STATIC", L"", SS_LEFT);
        events_ = child(L"LISTBOX", L"", WS_TABSTOP | LBS_NOINTEGRALHEIGHT);
        SetWindowSubclass(events_, field_proc, 3, reinterpret_cast<DWORD_PTR>(this));
        export_ = button(L"Exportar CSV", export_id);
        profile_ = combo(profile_id);
        profile_name_ = child(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
                              profile_name_id);
        add_profile_ = button(L"Novo perfil", add_profile_id);
        rename_profile_ = button(L"Renomear", rename_profile_id);
        delete_profile_ = button(L"Excluir", delete_profile_id);
        settings_mouse_ = combo(settings_mouse_id);
        device_name_ = child(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
                             device_name_id);
        sensitivity_ = child(L"EDIT", L"100", WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL,
                             sensitivity_id);
        swap_ = checkbox(L"Inverter botões", swap_id);
        color_ = combo(color_id);
        for (const auto* label : {L"Cor automática", L"Água", L"Lilás", L"Dourado",
                                  L"Azul", L"Coral", L"Lima", L"Personalizar…"}) {
            SendMessageW(color_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        }
        SendMessageW(color_, CB_SETCURSEL, 0, 0);
        save_device_ = button(L"Salvar mouse", save_device_id);
        theme_ = combo(theme_id);
        for (const auto* label : {L"Tema automático", L"Tema claro", L"Tema escuro"}) {
            SendMessageW(theme_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        }
        SendMessageW(theme_, CB_SETCURSEL, 0, 0);
        startup_ = checkbox(L"Iniciar com Windows", startup_id);
        columns(mice_, {L"Mouse", L"Nome", L"Tela", L"Posição", L"Mov.",
                        L"Bot.", L"Roda", L"Estado"});
        columns(screens_, {L"Tela", L"Resolução", L"Escala", L"Origem"});
        set_font();
        show_page();
    }

    void columns(HWND list_view, std::initializer_list<const wchar_t*> names) {
        int index = 0;
        for (const auto* name : names) {
            LVCOLUMNW column{};
            column.mask = LVCF_TEXT;
            column.pszText = const_cast<wchar_t*>(name);
            if (ListView_InsertColumn(list_view, index++, &column) == -1) {
                ui_error("ListView_InsertColumn");
            }
        }
    }

    void set_font() {
        auto font = [this](int size, int weight) {
            const auto result = CreateFontW(-scale(size), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            if (!result) ui_error("CreateFontW");
            return result;
        };
        const auto next = font(15, FW_NORMAL);
        for (const HWND child_window : children_) {
            SendMessageW(child_window, WM_SETFONT, reinterpret_cast<WPARAM>(next), TRUE);
        }
        for (const auto combo_box : {mode_, target_, steps_, profile_, settings_mouse_, color_, theme_}) {
            SendMessageW(combo_box, CB_SETITEMHEIGHT, 0, scale(31));
            SendMessageW(combo_box, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), scale(29));
        }
        for (const auto edit : {desktop_, instructions_, profile_name_, device_name_, sensitivity_}) {
            SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                         MAKELPARAM(scale(8), scale(8)));
        }
        if (font_) {
            DeleteObject(font_);
        }
        font_ = next;
        for (const auto old : {section_font_, heading_font_, detail_font_}) {
            if (old) DeleteObject(old);
        }
        section_font_ = font(18, FW_SEMIBOLD);
        heading_font_ = font(32, FW_SEMIBOLD);
        detail_font_ = font(13, FW_NORMAL);
        SendMessageW(status_, WM_SETFONT, reinterpret_cast<WPARAM>(detail_font_), TRUE);
        HIMAGELIST rows = ImageList_Create(1, scale(31), ILC_COLOR32, 1, 1);
        if (rows) {
            ListView_SetImageList(mice_, rows, LVSIL_SMALL);
            ListView_SetImageList(screens_, rows, LVSIL_SMALL);
            if (row_images_) ImageList_Destroy(row_images_);
            row_images_ = rows;
        }
    }

    void populate_profiles() {
        SendMessageW(profile_, CB_RESETCONTENT, 0, 0);
        for (const auto& profile : preferences_.profiles) {
            SendMessageW(profile_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(profile.name.c_str()));
        }
        SendMessageW(profile_, CB_SETCURSEL, preferences_.selected, 0);
        SendMessageW(theme_, CB_SETCURSEL, static_cast<WPARAM>(preferences_.theme), 0);
        if (!smoke_) {
            try {
                SendMessageW(startup_, BM_SETCHECK,
                             starts_with_windows() ? BST_CHECKED : BST_UNCHECKED, 0);
            } catch (const std::exception&) {
                SetWindowTextW(status_, L"Estado do início com Windows indisponível.");
            }
        }
        SetWindowTextW(profile_name_, preferences_.profiles[preferences_.selected].name.c_str());
    }

    bool dark_theme() const {
        if (preferences_.theme == Theme::dark) {
            return true;
        }
        if (preferences_.theme == Theme::light) {
            return false;
        }
        DWORD value = 1;
        DWORD bytes = sizeof(value);
        const LSTATUS result = RegGetValueW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &bytes);
        return result == ERROR_SUCCESS && value == 0;
    }

    void apply_theme() {
        const bool dark = dark_theme();
        palette_ = ui::colors(dark);
        if (theme_brush_) {
            DeleteObject(theme_brush_);
        }
        if (input_brush_) {
            DeleteObject(input_brush_);
        }
        if (panel_brush_) DeleteObject(panel_brush_);
        theme_brush_ = CreateSolidBrush(palette_.background);
        input_brush_ = CreateSolidBrush(palette_.field);
        panel_brush_ = CreateSolidBrush(palette_.panel);
        if (!theme_brush_ || !input_brush_ || !panel_brush_) {
            ui_error("CreateSolidBrush");
        }
        for (const HWND list_view : {mice_, screens_}) {
            ListView_SetBkColor(list_view, palette_.panel);
            ListView_SetTextBkColor(list_view, palette_.panel);
            ListView_SetTextColor(list_view, palette_.text);
        }
        HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        if (dwm) {
            using SetDwmAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
            const auto set_attribute = reinterpret_cast<SetDwmAttribute>(
                GetProcAddress(dwm, "DwmSetWindowAttribute"));
            if (set_attribute) {
                const BOOL enabled = dark ? TRUE : FALSE;
                set_attribute(window_, 20, &enabled, sizeof(enabled));
            }
            FreeLibrary(dwm);
        }
        InvalidateRect(window_, nullptr, TRUE);
        invalidate_map();
        for (const HWND control : children_) {
            InvalidateRect(control, nullptr, TRUE);
        }
    }

    RECT box(int left, int top, int right, int bottom) const noexcept {
        return {scale(left), scale(top) - scroll_y_, scale(right), scale(bottom) - scroll_y_};
    }

    void section(HDC dc, int left, int top, int right, int bottom) const noexcept {
        ui::rounded(dc, box(left, top, right, bottom), scale(22), palette_.panel, palette_.border);
    }

    void title(HDC dc, int left, int top, int right, const wchar_t* text) const noexcept {
        ui::label(dc, box(left, top, right, top + 26), text, section_font_, palette_.text);
    }

    void detail(HDC dc, int left, int top, int right, const wchar_t* text) const noexcept {
        ui::label(dc, box(left, top, right, top + 23), text, detail_font_, palette_.muted);
    }

    void draw_sidebar(HDC dc, RECT client) const noexcept {
        RECT rail{0, 0, scale(rail_width), client.bottom};
        ui::fill(dc, rail, palette_.rail);
        ui::fill(dc, {rail.right - 1, 0, rail.right, rail.bottom}, palette_.border);
        ui::rounded(dc, {scale(20), scale(28), scale(56), scale(64)}, scale(12),
                    palette_.accent, palette_.accent);
        ui::rounded(dc, {scale(27), scale(37), scale(41), scale(48)}, scale(4),
                    palette_.accent, palette_.accent_text);
        ui::rounded(dc, {scale(35), scale(43), scale(50), scale(55)}, scale(4),
                    palette_.accent, palette_.accent_text);
        ui::label(dc, {scale(67), scale(28), scale(177), scale(64)}, L"MouseSplit",
                  section_font_, palette_.text);
        if (client.bottom >= scale(360)) {
            const LONG footer = client.bottom - scale(92);
            ui::fill(dc, {scale(20), footer, scale(170), footer + 1}, palette_.border);
            ui::label(dc, {scale(20), footer + scale(11), scale(173), footer + scale(34)},
                      L"Parada de emergência", detail_font_, palette_.muted);
            ui::label(dc, {scale(20), footer + scale(34), scale(173), footer + scale(58)},
                      L"Ctrl + Alt + F10", font_, palette_.text);
        }
    }

    void draw_table_heading(HDC dc, HWND list_view, int left, int top, int right) const noexcept {
        const RECT area = box(left, top, right, top + 29);
        ui::rounded(dc, area, scale(8), palette_.field, palette_.field);
        const wchar_t* mouse_labels[]{L"Mouse", L"Nome", L"Monitor", L"Posição", L"Mov.",
                                       L"Botões", L"Roda", L"Estado"};
        const wchar_t* screen_labels[]{L"Tela", L"Resolução", L"Escala", L"Origem"};
        const bool mice = list_view == mice_;
        const auto labels = mice ? mouse_labels : screen_labels;
        LONG x = area.left;
        for (int index = 0; index < (mice ? 8 : 4); ++index) {
            const int width = ListView_GetColumnWidth(list_view, index);
            if (width > scale(14)) {
                ui::label(dc, {x + scale(10), area.top, x + width - scale(6), area.bottom},
                          labels[index], detail_font_, palette_.muted);
            }
            x += width;
        }
    }

    void draw_shell(HWND window) const noexcept {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        if (!dc) return;
        RECT client{};
        GetClientRect(window, &client);
        FillRect(dc, &paint.rcPaint, theme_brush_ ? theme_brush_ : GetSysColorBrush(COLOR_WINDOW));
        draw_sidebar(dc, client);
        const int left = content_left + 18;
        const int right = (std::max)(860, logical(client.right)) - margin;
        constexpr std::array<const wchar_t*, 3> headlines{L"Visão geral", L"Configurações", L"Diagnóstico"};
        constexpr std::array<const wchar_t*, 3> captions{
            L"Os mouses aparecem ao conectar.",
            L"Gerencie perfis, dispositivos e aparência.",
            L"Acompanhe a captura e exporte os eventos.",
        };
        const auto page = static_cast<std::size_t>(page_);
        ui::label(dc, box(content_left, 27, right - 315, 69), headlines[page],
                  heading_font_, palette_.text);
        detail(dc, content_left, 76, right - 305, captions[page]);
        ui::rounded(dc, box(right - 310, 35, right, 81), scale(16),
                    palette_.panel, palette_.border);
        ui::rounded(dc, box(right - 298, 51, right - 290, 59), scale(7),
                    palette_.success, palette_.success);
        if (page_ == Page::overview) {
            section(dc, content_left, 113, right, 395);
            title(dc, left, 126, right - 18, L"Mouses");
            detail(dc, left, 152, right - 18, L"Mova um mouse para destacar a linha dele.");
            if (devices_.empty()) {
                detail(dc, left, 218, right - 18, L"Nenhum mouse detectado.");
            }
            draw_table_heading(dc, mice_, left, 181, right - 18);
            section(dc, content_left, 412, right, 662);
            title(dc, left, 423, right - 160, L"Monitores");
            detail(dc, left, 451, right - 155, L"Arraste um mouse para a tela desejada.");
        } else if (page_ == Page::settings) {
            section(dc, content_left, 142, right, 242);
            title(dc, left, 150, right - 18, L"Perfis");
            section(dc, content_left, 257, right, 501);
            title(dc, left, 267, right - 18, L"Preferências por mouse");
            detail(dc, left, 367, left + 214, L"Nome");
            detail(dc, left + 220, 367, left + 339, L"Sensibilidade (%)");
            detail(dc, left + 343, 367, right - 18, L"Cor do cursor");
            section(dc, content_left, 518, right, 640);
            title(dc, left, 532, right - 18, L"Aparência e inicialização");
        } else {
            section(dc, content_left, 140, right, 353);
            title(dc, left, 144, right - 18, L"Desktop de entrada");
            section(dc, content_left, 369, right, 672);
            const int step_width = (std::max)(258, (right - content_left - 60) * 42 / 100);
            const int events_left = left + step_width + 26;
            title(dc, left, 375, events_left - 14, L"Validação assistida");
            title(dc, events_left, 375, right - 18, L"Eventos recentes");
            section(dc, content_left, 684, right, 1007);
            title(dc, left, 689, right - 18, L"Inventário detalhado");
            draw_table_heading(dc, mice_, left, 720, right - 18);
            draw_table_heading(dc, screens_, left, 889, right - 18);
        }
        if (scroll_limit_ > 0) {
            const auto track = scrollbar_track(client);
            ui::rounded(dc, track, scale(7), palette_.rail, palette_.rail);
            ui::rounded(dc, scrollbar_thumb(track), scale(7), palette_.dot, palette_.dot);
        }
        EndPaint(window, &paint);
    }

    void draw_nav_icon(HDC dc, int id, LONG left, LONG top, COLORREF color, COLORREF background) const noexcept {
        if (id == overview_page_id) {
            ui::rounded(dc, {left, top + scale(1), left + scale(15), top + scale(12)},
                        scale(4), background, color);
            ui::fill(dc, {left + scale(5), top + scale(14), left + scale(11), top + scale(15)}, color);
        } else {
            for (int index = 0; index < 3; ++index) {
                const LONG y = top + scale(3 + index * 5);
                if (id == settings_page_id) {
                    const LONG knob = left + scale(index == 1 ? 9 : 3);
                    ui::fill(dc, {left, y, left + scale(15), y + 1}, color);
                    ui::fill(dc, {knob, y - scale(2), knob + scale(2), y + scale(3)}, color);
                } else {
                    ui::fill(dc, {left, y, left + scale(5 + index * 5), y + scale(2)}, color);
                }
            }
        }
    }

    void draw_button(const DRAWITEMSTRUCT& draw) const {
        const auto id = static_cast<int>(draw.CtlID);
        const bool nav = id >= overview_page_id && id <= diagnostics_page_id;
        const bool selected = nav && id - overview_page_id == static_cast<int>(page_);
        const bool primary = id == quick_id || id == start_id || id == save_device_id || id == export_id;
        const bool disabled = (draw.itemState & ODS_DISABLED) != 0;
        const bool pressed = (draw.itemState & ODS_SELECTED) != 0;
        const bool hovered = (SendMessageW(draw.hwndItem, BM_GETSTATE, 0, 0) & BST_HOT) != 0;
        const bool focused = (draw.itemState & ODS_FOCUS) != 0;
        const auto base = nav ? palette_.rail :
            (id == stop_id && page_ != Page::overview) || id == export_id
                ? palette_.background : palette_.panel;
        ui::fill(draw.hDC, draw.rcItem, base);
        const auto accent = primary && !disabled;
        const auto face = accent ? palette_.accent :
            selected || pressed ? palette_.selected :
            hovered && !disabled ? palette_.hover : nav ? palette_.rail : palette_.field;
        const auto stroke = focused && !accent ? palette_.accent :
            nav || accent ? face : palette_.border;
        ui::rounded(draw.hDC, draw.rcItem, scale(10), face, stroke);
        auto label = control_text(draw.hwndItem);
        label.erase(std::remove(label.begin(), label.end(), L'&'), label.end());
        const auto ink = accent ? palette_.accent_text : selected ? palette_.accent :
                         disabled ? palette_.muted : palette_.text;
        auto text_area = draw.rcItem;
        InflateRect(&text_area, -scale(6), 0);
        if (nav) {
            draw_nav_icon(draw.hDC, id, text_area.left + scale(4),
                          (text_area.top + text_area.bottom - scale(16)) / 2, ink, face);
            text_area.left += scale(30);
            if (selected) {
                const LONG y = text_area.top + scale(11);
                ui::fill(draw.hDC, {draw.rcItem.left, y, draw.rcItem.left + scale(3), y + scale(18)},
                         palette_.accent);
            }
        }
        ui::label(draw.hDC, text_area, label.c_str(), font_, ink,
                  (nav ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (focused && accent) {
            RECT focus = draw.rcItem;
            InflateRect(&focus, -scale(3), -scale(3));
            DrawFocusRect(draw.hDC, &focus);
        }
    }

    void draw_list_row(const DRAWITEMSTRUCT& draw) const noexcept {
        if (draw.itemID == static_cast<UINT>(-1)) return;
        const bool mice = draw.hwndItem == mice_;
        const auto row = static_cast<int>(draw.itemID);
        const bool active = (ListView_GetItemState(draw.hwndItem, row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
        const auto face = active ? palette_.selected : palette_.panel;
        ui::fill(draw.hDC, draw.rcItem, face);
        const bool moving = mice && draw.itemID < rows_.size() && recently_active(rows_[draw.itemID], GetTickCount64());
        if (active || moving) {
            ui::fill(draw.hDC, {draw.rcItem.left, draw.rcItem.top,
                      draw.rcItem.left + scale(3), draw.rcItem.bottom}, moving ? palette_.success : palette_.accent);
        }
        ui::fill(draw.hDC, {draw.rcItem.left, draw.rcItem.bottom - 1,
                  draw.rcItem.right, draw.rcItem.bottom}, palette_.border);
        LONG x = draw.rcItem.left;
        for (int index = 0; index < (mice ? 8 : 4); ++index) {
            const int width = ListView_GetColumnWidth(draw.hwndItem, index);
            if (width <= scale(14)) {
                x += width;
                continue;
            }
            wchar_t value[160]{};
            ListView_GetItemText(draw.hwndItem, row, index, value, static_cast<int>(std::size(value)));
            RECT cell{x + scale(10), draw.rcItem.top, x + width - scale(6), draw.rcItem.bottom};
            if (mice && index == 0 && draw.itemID < device_tuning_.size()) {
                const auto rgb = device_color(draw.itemID);
                const auto color = RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
                const LONG y = (cell.top + cell.bottom - scale(9)) / 2;
                ui::rounded(draw.hDC, {cell.left, y, cell.left + scale(9), y + scale(9)},
                            scale(9), color, color);
                cell.left += scale(18);
            }
            const auto ink = moving && index == 7 ? palette_.success :
                             active || index < 2 ? palette_.text : palette_.muted;
            ui::label(draw.hDC, cell, value, font_, ink);
            x += width;
        }
        if ((draw.itemState & ODS_FOCUS) && GetFocus() == draw.hwndItem) {
            RECT focus = draw.rcItem;
            InflateRect(&focus, -scale(3), 0);
            HBRUSH stroke = CreateSolidBrush(palette_.accent);
            if (stroke) {
                FrameRect(draw.hDC, &focus, stroke);
                DeleteObject(stroke);
            }
        }
    }

    std::wstring combo_text(HWND control, LRESULT item) const {
        const auto length = SendMessageW(control, CB_GETLBTEXTLEN, static_cast<WPARAM>(item), 0);
        if (length == CB_ERR) return L"";
        std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
        const auto copied = SendMessageW(control, CB_GETLBTEXT, static_cast<WPARAM>(item),
                                         reinterpret_cast<LPARAM>(text.data()));
        if (copied == CB_ERR) return L"";
        text.resize(static_cast<std::size_t>(copied));
        return text;
    }

    void draw_combo_item(const DRAWITEMSTRUCT& draw) const {
        const bool selected = (draw.itemState & ODS_SELECTED) != 0;
        ui::fill(draw.hDC, draw.rcItem, selected ? palette_.selected : palette_.field);
        auto text_area = draw.rcItem;
        InflateRect(&text_area, -scale(10), 0);
        const auto text = combo_text(draw.hwndItem, draw.itemID);
        ui::label(draw.hDC, text_area, text.c_str(), font_, palette_.text);
    }

    void draw_field(HWND window, HDC dc, bool check) const {
        RECT area{};
        GetClientRect(window, &area);
        const bool enabled = IsWindowEnabled(window) != FALSE;
        const bool focused = GetFocus() == window;
        ui::fill(dc, area, palette_.panel);
        if (check) {
            const bool checked = SendMessageW(window, BM_GETCHECK, 0, 0) == BST_CHECKED;
            const LONG y = (area.bottom - scale(17)) / 2;
            ui::rounded(dc, {0, y, scale(17), y + scale(17)}, scale(5),
                        checked ? palette_.accent : palette_.field,
                        focused ? palette_.accent : palette_.border);
            if (checked) {
                ui::label(dc, {0, y - 1, scale(17), y + scale(16)}, L"✓", detail_font_,
                          palette_.accent_text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            area.left += scale(25);
            const auto text = control_text(window);
            ui::label(dc, area, text.c_str(), font_, enabled ? palette_.text : palette_.muted);
            return;
        }
        ui::rounded(dc, area, scale(10), palette_.field, focused ? palette_.accent : palette_.border);
        const auto selected = SendMessageW(window, CB_GETCURSEL, 0, 0);
        const auto text = combo_text(window, selected);
        const auto ink = enabled ? palette_.text : palette_.muted;
        ui::label(dc, {scale(11), 0, area.right - scale(28), area.bottom}, text.c_str(), font_, ink);
        const LONG x = area.right - scale(19);
        const LONG y = area.bottom / 2;
        const auto pen = CreatePen(PS_SOLID, (std::max)(1, scale(1)), palette_.muted);
        if (pen) {
            const auto previous = SelectObject(dc, pen);
            MoveToEx(dc, x - scale(4), y - scale(2), nullptr);
            LineTo(dc, x, y + scale(2));
            LineTo(dc, x + scale(5), y - scale(3));
            SelectObject(dc, previous);
            DeleteObject(pen);
        }
    }

    static LRESULT CALLBACK field_proc(HWND window, UINT message, WPARAM wp, LPARAM lp,
                                       UINT_PTR id, DWORD_PTR reference) noexcept {
        const auto* self = reinterpret_cast<DiagnosticWindow*>(reference);
        if (id == 3) {
            if (message == WM_MOUSEWHEEL) {
                const auto top = SendMessageW(window, LB_GETTOPINDEX, 0, 0);
                const auto position = (std::max)(LRESULT{0}, top -
                    static_cast<LRESULT>(GET_WHEEL_DELTA_WPARAM(wp)) * 3 / WHEEL_DELTA);
                SendMessageW(window, LB_SETTOPINDEX, static_cast<WPARAM>(position), 0);
                return 0;
            }
            if (message == WM_NCDESTROY) RemoveWindowSubclass(window, field_proc, id);
            return DefSubclassProc(window, message, wp, lp);
        }
        if (message == WM_PAINT || message == WM_PRINTCLIENT) {
            PAINTSTRUCT paint{};
            const HDC dc = message == WM_PAINT ? BeginPaint(window, &paint) : reinterpret_cast<HDC>(wp);
            try {
                if (dc) self->draw_field(window, dc, id == 2);
            } catch (...) {
                if (message == WM_PAINT && dc) EndPaint(window, &paint);
                return DefSubclassProc(window, message, wp, lp);
            }
            if (message == WM_PAINT && dc) EndPaint(window, &paint);
            return 0;
        }
        if (message == WM_ERASEBKGND) return 1;
        if (message == WM_NCDESTROY) RemoveWindowSubclass(window, field_proc, id);
        const LRESULT result = DefSubclassProc(window, message, wp, lp);
        switch (message) {
        case CB_SETCURSEL: case BM_SETCHECK: case WM_SETTEXT: case WM_ENABLE:
        case WM_SETFOCUS: case WM_KILLFOCUS: case WM_KEYDOWN: case WM_KEYUP: case WM_LBUTTONUP:
            InvalidateRect(window, nullptr, FALSE);
            break;
        }
        return result;
    }

    bool add_tray() {
        NOTIFYICONDATAW icon{};
        icon.cbSize = sizeof(icon);
        icon.hWnd = window_;
        icon.uID = tray_icon_id;
        icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        icon.uCallbackMessage = tray_message;
        icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        wcscpy_s(icon.szTip, L"MouseSplit · diagnóstico");
        if (!Shell_NotifyIconW(NIM_ADD, &icon)) {
            return false;
        }
        icon.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &icon);
        tray_available_ = true;
        return true;
    }

    void remove_tray() noexcept {
        if (!tray_available_) {
            return;
        }
        NOTIFYICONDATAW icon{};
        icon.cbSize = sizeof(icon);
        icon.hWnd = window_;
        icon.uID = tray_icon_id;
        Shell_NotifyIconW(NIM_DELETE, &icon);
        tray_available_ = false;
    }

    void tray_action(LPARAM event) {
        const UINT kind = LOWORD(event);
        if (kind == WM_LBUTTONDBLCLK || kind == NIN_SELECT || kind == NIN_KEYSELECT) {
            ShowWindow(window_, SW_RESTORE);
            SetForegroundWindow(window_);
            return;
        }
        if (kind != WM_CONTEXTMENU && kind != WM_RBUTTONUP) {
            return;
        }
        HMENU menu = CreatePopupMenu();
        if (!menu) {
            return;
        }
        AppendMenuW(menu, MF_STRING, 1, L"Abrir MouseSplit");
        AppendMenuW(menu, MF_STRING, 2, L"Restaurar entrada nativa");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, 3, L"Sair");
        POINT location{};
        if (!GetCursorPos(&location)) {
            location = {0, 0};
        }
        SetForegroundWindow(window_);
        const UINT selected = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                             location.x, location.y, 0, window_, nullptr);
        DestroyMenu(menu);
        if (selected == 1) {
            ShowWindow(window_, SW_RESTORE);
        } else if (selected == 2) {
            restore();
        } else if (selected == 3) {
            SendMessageW(window_, WM_CLOSE, 0, 0);
        }
    }

    bool persist(const Preferences& previous) {
        if (smoke_) {
            return true;
        }
        if (!preferences_available_) {
            preferences_ = previous;
            SetWindowTextW(status_, L"Preferências indisponíveis. O arquivo anterior foi preservado.");
            return false;
        }
        try {
            save_preferences(preferences_path_, preferences_);
            return true;
        } catch (const std::system_error& error) {
            preferences_ = previous;
            const auto status = L"Falha ao salvar preferências (Windows " +
                std::to_wstring(error.code().value()) + L"). Alteração não aplicada.";
            SetWindowTextW(status_, status.c_str());
            note(status);
            return false;
        } catch (const std::exception&) {
            preferences_ = previous;
            SetWindowTextW(status_, L"Falha ao salvar preferências. Nenhuma alteração foi aplicada.");
            note(L"Falha ao salvar preferências; alteração não aplicada.");
            return false;
        }
    }

    Profile& profile_settings() {
        return preferences_.profiles.at(preferences_.selected);
    }

    const Profile& profile_settings() const {
        return preferences_.profiles.at(preferences_.selected);
    }

    int scale(int value) const {
        return MulDiv(value, static_cast<int>(dpi_ ? dpi_ : 96), 96);
    }

    static std::vector<RECT> project_tiles(const std::vector<Monitor>& monitors,
                                            RECT area, int padding_x, int padding_y) {
        std::vector<RECT> tiles;
        if (monitors.empty() || area.right - area.left <= padding_x ||
            area.bottom - area.top <= padding_y) {
            return tiles;
        }
        std::int64_t left = monitors.front().bounds.left;
        std::int64_t top = monitors.front().bounds.top;
        std::int64_t right = monitors.front().bounds.right;
        std::int64_t bottom = monitors.front().bounds.bottom;
        for (const auto& monitor : monitors) {
            left = (std::min)(left, std::int64_t{monitor.bounds.left});
            top = (std::min)(top, std::int64_t{monitor.bounds.top});
            right = (std::max)(right, std::int64_t{monitor.bounds.right});
            bottom = (std::max)(bottom, std::int64_t{monitor.bounds.bottom});
        }
        if (right <= left || bottom <= top) {
            return tiles;
        }
        const double available_width = static_cast<double>(area.right - area.left - padding_x);
        const double available_height = static_cast<double>(area.bottom - area.top - padding_y);
        const double factor = (std::min)(available_width / static_cast<double>(right - left),
                                         available_height / static_cast<double>(bottom - top));
        const int drawing_width = static_cast<int>((right - left) * factor);
        const int drawing_height = static_cast<int>((bottom - top) * factor);
        const int offset_x = area.left + (area.right - area.left - drawing_width) / 2;
        const int offset_y = area.top + (area.bottom - area.top - drawing_height) / 2;
        tiles.reserve(monitors.size());
        for (const auto& monitor : monitors) {
            const RECT bounds = monitor.bounds;
            const int x = offset_x + static_cast<int>((bounds.left - left) * factor);
            const int y = offset_y + static_cast<int>((bounds.top - top) * factor);
            const int width = (std::max)(1, static_cast<int>((bounds.right - bounds.left) * factor));
            const int height = (std::max)(1, static_cast<int>((bounds.bottom - bounds.top) * factor));
            tiles.push_back({x, y, x + width, y + height});
        }
        return tiles;
    }

    std::vector<RECT> monitor_tiles(RECT area) const {
        return project_tiles(monitors_, area, scale(64), scale(27));
    }

    static int tile_at(const std::vector<RECT>& tiles, POINT point) {
        for (std::size_t index = 0; index < tiles.size(); ++index) {
            if (PtInRect(&tiles[index], point)) return static_cast<int>(index);
        }
        return -1;
    }

    void smoke_checks() {
        if (!passive_registration_present()) {
            throw std::runtime_error("Passive Raw Input registration smoke failed");
        }
        if (devices_.size() >= 2) {
            const auto now = GetTickCount64();
            const auto original_first = rows_[0].active_at;
            RAWINPUT sample{};
            sample.header.hDevice = devices_[1].handle;
            sample.data.mouse.lLastX = 1;
            observe_mouse(sample, now);
            if (rows_[0].active_at != original_first || rows_[1].active_at != now) {
                throw std::runtime_error("Passive per-device input smoke failed");
            }
            sample.header.hDevice = devices_[0].handle;
            sample.data.mouse.ulExtraInformation = injected_marker;
            observe_mouse(sample, now);
            if (rows_[0].active_at != original_first) {
                throw std::runtime_error("Passive injected input smoke failed");
            }
            const auto number = rows_[1].number;
            bool notified = false;
            controller_.set_wakeup([&notified] { notified = true; });
            SendMessageW(controller_.passive_window(), WM_INPUT_DEVICE_CHANGE, GIDC_ARRIVAL,
                         reinterpret_cast<LPARAM>(devices_[1].handle));
            controller_.set_wakeup({});
            if (!notified) {
                throw std::runtime_error("Passive arrival notification smoke failed");
            }
            refresh();
            if (rows_[1].number != number || rows_[1].active_at != now) {
                throw std::runtime_error("Passive device identity refresh smoke failed");
            }
        }
        const std::vector<Monitor> arrangement{
            {{-1200, -900, 0, 1000}, L"vertical", false, L"vertical"},
            {{0, 0, 1920, 1080}, L"primary", true, L"primary"},
        };
        const auto projected = project_tiles(arrangement, {0, 0, 620, 300}, 48, 40);
        if (projected.size() != 2 || projected[0].left >= projected[1].left ||
            projected[0].top >= projected[1].top || projected[0].bottom <= projected[1].top ||
            projected[1].right > 620 || projected[0].top < 0) {
            throw std::runtime_error("Monitor map geometry smoke failed");
        }
        for (int index = 0; index < 2; ++index) {
            const auto& tile = projected[static_cast<std::size_t>(index)];
            const POINT midpoint{(tile.left + tile.right) / 2, (tile.top + tile.bottom) / 2};
            if (tile_at(projected, midpoint) != index) {
                throw std::runtime_error("Monitor map synthetic hit test smoke failed");
            }
        }
        RECT area{};
        GetClientRect(map_, &area);
        const auto actual = monitor_tiles(area);
        if (actual.size() != monitors_.size()) {
            throw std::runtime_error("Monitor map population smoke failed");
        }
        for (std::size_t index = 0; index < actual.size(); ++index) {
            const POINT midpoint{(actual[index].left + actual[index].right) / 2,
                                 (actual[index].top + actual[index].bottom) / 2};
            if (monitor_at(midpoint) != static_cast<int>(index)) {
                throw std::runtime_error("Monitor map hit test smoke failed");
            }
        }
        const auto visible = [](HWND control) {
            return (GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) != 0;
        };
        if (!visible(map_) || !visible(quick_) || visible(mode_) || visible(desktop_) || visible(profile_)) {
            throw std::runtime_error("Overview navigation smoke failed");
        }
        switch_page(Page::diagnostics);
        if (visible(map_) || visible(quick_) || !visible(mode_) || !visible(desktop_) ||
            (!devices_.empty() && !visible(mice_))) {
            throw std::runtime_error("Diagnostics navigation smoke failed");
        }
        scroll(SB_BOTTOM);
        switch_page(Page::settings);
        if (visible(mice_) || visible(desktop_) || !visible(profile_) || scroll_y_ != 0) {
            throw std::runtime_error("Settings navigation smoke failed");
        }
        if (!devices_.empty()) {
            ListView_SetItemState(mice_, 0, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
            SetWindowTextW(device_name_, L"Smoke mouse");
            SetWindowTextW(sensitivity_, L"125");
            SendMessageW(swap_, BM_SETCHECK, BST_CHECKED, 0);
            SendMessageW(color_, CB_SETCURSEL, 1, 0);
            save_device();
            const auto found = profile_settings().devices.find(devices_.front().path);
            if (found == profile_settings().devices.end() || found->second.name != L"Smoke mouse" ||
                found->second.tuning.sensitivity_milli != 1250 ||
                !found->second.tuning.swap_buttons ||
                found->second.tuning.color != cursor_color(0)) {
                throw std::runtime_error("Device settings smoke failed");
            }
        }
        switch_page(Page::overview);
    }

    int monitor_at(POINT client_position) const {
        if (!map_) {
            return -1;
        }
        RECT area{};
        GetClientRect(map_, &area);
        const auto tiles = monitor_tiles(area);
        return tile_at(tiles, client_position);
    }

    void draw_map(HDC dc, RECT area) const {
        ui::fill(dc, area, palette_.panel);
        ui::rounded(dc, area, scale(16), palette_.background, palette_.border);
        for (LONG y = area.top + scale(13); y < area.bottom - scale(8); y += scale(17)) {
            for (LONG x = area.left + scale(13); x < area.right - scale(8); x += scale(17)) {
                SetPixelV(dc, x, y, palette_.dot);
            }
        }
        const auto tiles = monitor_tiles(area);
        if (tiles.empty()) {
            ui::label(dc, area, L"Nenhum monitor disponível", font_, palette_.muted,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return;
        }
        for (std::size_t index = 0; index < tiles.size(); ++index) {
            auto tile = tiles[index];
            if (tile.right - tile.left > scale(12) && tile.bottom - tile.top > scale(12)) {
                InflateRect(&tile, -scale(4), -scale(3));
            }
            const bool highlighted = static_cast<int>(index) == hovered_monitor_ ||
                (GetFocus() == map_ && selection(target_) == index);
            const bool primary = monitors_[index].primary;
            const auto face = highlighted ? palette_.selected : palette_.field;
            ui::rounded(dc, tile, scale(14), face, highlighted ? palette_.accent : palette_.border);
            if (tile.right - tile.left < scale(60) || tile.bottom - tile.top < scale(47)) {
                const auto number = std::to_wstring(index + 1);
                ui::label(dc, tile, number.c_str(), section_font_, palette_.text,
                          DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                continue;
            }
            const LONG left = tile.left + scale(13);
            const LONG right = tile.right - scale(10);
            const auto heading = L"Tela " + std::to_wstring(index + 1);
            ui::label(dc, {left, tile.top + scale(7), right, tile.top + scale(34)},
                      heading.c_str(), section_font_, palette_.text);
            if (primary && tile.right - tile.left >= scale(132)) {
                ui::label(dc, {left, tile.top + scale(7), right, tile.top + scale(34)},
                          L"Principal", detail_font_, palette_.accent, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
            const RECT bounds = monitors_[index].bounds;
            const auto resolution = std::to_wstring(bounds.right - bounds.left) + L" × " +
                std::to_wstring(bounds.bottom - bounds.top) +
                (index < monitor_dpi_.size() && monitor_dpi_[index]
                    ? L"  ·  " + std::to_wstring(MulDiv(static_cast<int>(monitor_dpi_[index]), 100, 96)) + L"%"
                    : L"");
            if (tile.bottom - tile.top > scale(56)) {
                ui::label(dc, {left, tile.top + scale(34), right, tile.top + scale(55)},
                          resolution.c_str(), detail_font_, palette_.muted);
            }
            if (tile.bottom - tile.top < scale(82)) continue;
            std::size_t count = 0;
            std::size_t automatic = 0;
            LONG marker = left;
            const LONG y = tile.bottom - scale(18);
            for (std::size_t mouse = 0; mouse < rows_.size(); ++mouse) {
                if (rows_[mouse].monitor != index) continue;
                ++count;
                if (!rows_[mouse].assigned) ++automatic;
                if (count > 3) continue;
                const auto rgb = device_color(mouse);
                const auto color = RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
                ui::rounded(dc, {marker, y, marker + scale(7), y + scale(7)}, scale(7), color, color);
                marker += scale(13);
            }
            const auto mice = count == 0 ? std::wstring(L"Sem mouse associado") :
                std::to_wstring(count) + (count == 1 ? L" mouse" : L" mouses") +
                (automatic == count ? L"  ·  auto" : L"");
            ui::label(dc, {marker, y - scale(6), right, y + scale(13)}, mice.c_str(),
                      detail_font_, palette_.muted);
        }
    }

    void paint_map(HWND window) const {
        PAINTSTRUCT paint{};
        HDC target_dc = BeginPaint(window, &paint);
        if (!target_dc) {
            return;
        }
        RECT area{};
        GetClientRect(window, &area);
        const int width = area.right - area.left;
        const int height = area.bottom - area.top;
        HDC memory_dc = CreateCompatibleDC(target_dc);
        HBITMAP bitmap = memory_dc ? CreateCompatibleBitmap(target_dc, width, height) : nullptr;
        if (memory_dc && bitmap) {
            const HGDIOBJ old_bitmap = SelectObject(memory_dc, bitmap);
            const HGDIOBJ old_font = font_ ? SelectObject(memory_dc, font_) : nullptr;
            draw_map(memory_dc, area);
            BitBlt(target_dc, 0, 0, width, height, memory_dc, 0, 0, SRCCOPY);
            if (old_font) SelectObject(memory_dc, old_font);
            SelectObject(memory_dc, old_bitmap);
        } else {
            draw_map(target_dc, area);
        }
        if (bitmap) DeleteObject(bitmap);
        if (memory_dc) DeleteDC(memory_dc);
        EndPaint(window, &paint);
    }

    void invalidate_map() const {
        if (map_) {
            InvalidateRect(map_, nullptr, FALSE);
        }
    }

    static LRESULT CALLBACK map_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) noexcept {
        if (message == WM_NCCREATE) {
            const auto& creation = *reinterpret_cast<const CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(window, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(creation.lpCreateParams));
        }
        auto* self = reinterpret_cast<DiagnosticWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) {
            return DefWindowProcW(window, message, wp, lp);
        }
        try {
            if (message == WM_PAINT) {
                self->paint_map(window);
                return 0;
            }
            if (message == WM_ERASEBKGND) {
                return 1;
            }
            if (message == WM_LBUTTONUP && !self->worker_.joinable()) {
                const POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                const int target = self->monitor_at(at);
                const int mouse = ListView_GetNextItem(self->mice_, -1, LVNI_SELECTED);
                if (target >= 0 && mouse >= 0) {
                    self->associate(static_cast<std::size_t>(mouse),
                                    static_cast<std::size_t>(target));
                }
                return 0;
            }
            if (message == WM_KEYDOWN && (wp == VK_LEFT || wp == VK_RIGHT)) {
                if (!self->monitors_.empty()) {
                    const auto current = self->selection(self->target_);
                    const auto next = wp == VK_LEFT
                        ? (current + self->monitors_.size() - 1) % self->monitors_.size()
                        : (current + 1) % self->monitors_.size();
                    SendMessageW(self->target_, CB_SETCURSEL, next, 0);
                    InvalidateRect(window, nullptr, FALSE);
                }
                return 0;
            }
            if (message == WM_KEYDOWN && wp == VK_RETURN && !self->worker_.joinable()) {
                const auto target = self->selection(self->target_);
                const int mouse = ListView_GetNextItem(self->mice_, -1, LVNI_SELECTED);
                if (mouse >= 0) self->associate(static_cast<std::size_t>(mouse), target);
                return 0;
            }
        } catch (...) {
            self->stop_ = true;
            SetWindowTextW(self->status_, L"Falha ao desenhar o mapa de telas.");
        }
        return DefWindowProcW(window, message, wp, lp);
    }

    void place(HWND control, int left, int top, int width, int height) const {
        if (control) {
            MoveWindow(control, scale(left), scale(top) - scroll_y_,
                       scale(width), scale(height), TRUE);
        }
    }

    RECT work_area() const {
        MONITORINFO info{sizeof(info)};
        if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &info)) {
            return info.rcWork;
        }
        return {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }

    void fit_window() const {
        const RECT area = work_area();
        const auto width = (std::min)(static_cast<int>(area.right - area.left), scale(1160));
        const auto height = (std::min)(static_cast<int>(area.bottom - area.top), scale(788));
        SetWindowPos(window_, nullptr, area.left + (area.right - area.left - width) / 2,
                     area.top + (area.bottom - area.top - height) / 2,
                     width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    }

    static constexpr int rail_width = 190;
    static constexpr int content_left = rail_width + 28;
    static constexpr int margin = 28;

    int logical(int pixels) const {
        return MulDiv(pixels, 96, static_cast<int>(dpi_ ? dpi_ : 96));
    }

    void show_page() {
        auto show = [](bool visible, std::initializer_list<HWND> controls) {
            for (const auto control : controls) ShowWindow(control, visible ? SW_SHOWNA : SW_HIDE);
        };
        show(page_ == Page::overview, {identify_, quick_, map_, target_, assign_});
        show(page_ == Page::settings, {profile_, profile_name_, add_profile_, rename_profile_,
            delete_profile_, settings_mouse_, device_name_, sensitivity_, swap_, color_, save_device_,
            theme_, startup_});
        show(page_ == Page::diagnostics, {desktop_, native_, steps_, instructions_, begin_, pass_,
            fail_, blocked_, result_, events_, export_, screens_, refresh_, mode_, start_});
        show(page_ != Page::overview, {stop_button_});
        show(page_ != Page::settings && !devices_.empty(), {mice_});
    }

    void switch_page(Page page) {
        if (page == page_) return;
        if (dragging_mouse_ >= 0) cancel_drag();
        page_ = page;
        scroll_y_ = 0;
        show_page();
        update_rows(GetTickCount64());
        layout();
        for (const auto nav : navigation_) InvalidateRect(nav, nullptr, TRUE);
    }

    void layout() {
        if (!settings_mouse_) return;
        RECT client{};
        GetClientRect(window_, &client);
        const int width = (std::max)(860, logical(client.right));
        const int height = page_ == Page::diagnostics ? 1024 : page_ == Page::overview ? 680 : 665;
        scroll_limit_ = (std::max)(0, scale(height) - static_cast<int>(client.bottom));
        scroll_y_ = std::clamp(scroll_y_, 0, scroll_limit_);
        for (std::size_t index = 0; index < navigation_.size(); ++index) {
            MoveWindow(navigation_[index], scale(14), scale(111 + 48 * static_cast<int>(index)),
                       scale(rail_width - 28), scale(40), TRUE);
        }
        const int right = width - margin;
        const int content = right - content_left;
        const int left = content_left + 18;
        place(status_, right - 282, 45, 267, 33);
        if (page_ == Page::overview) {
            place(mice_, left, 213, content - 36, 132);
            place(target_, left, 350, 122, 214);
            place(assign_, left + 132, 350, 142, 34);
            place(quick_, right - 168, 350, 150, 34);
            place(identify_, right - 145, 426, 127, 32);
            place(map_, left, 481, content - 36, 163);
        } else if (page_ == Page::settings) {
            place(stop_button_, right - 176, 95, 176, 34);
            const int profile_width = (content - 320) / 2;
            place(profile_, left, 191, profile_width, 218);
            place(profile_name_, left + profile_width + 10, 194, profile_width, 29);
            const int profile_actions = left + profile_width * 2 + 22;
            place(add_profile_, profile_actions, 191, 94, 34);
            place(rename_profile_, profile_actions + 102, 191, 84, 34);
            place(delete_profile_, profile_actions + 194, 191, 74, 34);
            place(settings_mouse_, left, 307, 199, 217);
            place(device_name_, left, 392, 204, 30);
            place(sensitivity_, left + 220, 392, 106, 30);
            place(color_, left + 343, 390, 180, 262);
            place(swap_, left, 445, 180, 30);
            place(save_device_, right - 154, 444, 138, 34);
            place(theme_, left, 582, 194, 166);
            place(startup_, left + 224, 583, 213, 31);
        } else {
            place(mode_, left, 95, 130, 192);
            place(start_, left + 139, 95, 100, 34);
            place(refresh_, right - 108, 142, 90, 26);
            place(desktop_, left, 171, content - 36, 85);
            place(native_, left, 274, content - 36, 70);
            const int step_width = (std::max)(258, (content - 60) * 42 / 100);
            const int events_left = left + step_width + 26;
            place(steps_, left, 407, step_width, 324);
            place(instructions_, left, 447, step_width, 72);
            place(begin_, left, 526, 112, 31);
            place(pass_, left + 122, 526, 90, 31);
            place(fail_, left, 563, 92, 31);
            place(blocked_, left + 101, 563, 91, 31);
            place(result_, left, 602, step_width, 53);
            place(events_, events_left, 405, right - events_left - 18, 244);
            place(export_, right - 164, 95, 164, 34);
            place(stop_button_, right - 350, 95, 176, 34);
            place(mice_, left, 752, content - 36, 128);
            place(screens_, left, 921, content - 36, 68);
        }
        const int table = content - 36;
        const auto weights = page_ == Page::diagnostics
            ? std::array<int, 8>{16, 17, 13, 14, 8, 7, 7, 18}
            : std::array<int, 8>{40, 0, 28, 0, 0, 0, 0, 32};
        for (std::size_t index = 0; index < weights.size(); ++index) {
            ListView_SetColumnWidth(mice_, static_cast<int>(index), scale(table * weights[index] / 100));
        }
        constexpr std::array<int, 4> screen_weights{19, 24, 18, 39};
        for (std::size_t index = 0; index < screen_weights.size(); ++index) {
            ListView_SetColumnWidth(screens_, static_cast<int>(index),
                                    scale(table * screen_weights[index] / 100));
        }
        InvalidateRect(window_, nullptr, TRUE);
    }

    void scroll(UINT action) {
        RECT client{};
        GetClientRect(window_, &client);
        int position = scroll_y_;
        switch (action) {
        case SB_LINEUP: position -= scale(54); break;
        case SB_LINEDOWN: position += scale(54); break;
        case SB_PAGEUP: position -= client.bottom; break;
        case SB_PAGEDOWN: position += client.bottom; break;
        case SB_TOP: position = 0; break;
        case SB_BOTTOM: position = scroll_limit_; break;
        default: return;
        }
        set_scroll(position);
    }

    RECT scrollbar_track(RECT client) const noexcept {
        return {client.right - scale(12), scale(14), client.right - scale(5),
                client.bottom - scale(14)};
    }

    RECT scrollbar_thumb(RECT track) const noexcept {
        const auto length = (std::max)(1L, track.bottom - track.top);
        const auto viewport = length + scale(28);
        const auto height = (std::min)(length, (std::max)(static_cast<LONG>(scale(32)),
            static_cast<LONG>(MulDiv(length, viewport, viewport + scroll_limit_))));
        const auto offset = scroll_limit_ ? MulDiv(scroll_y_, length - height, scroll_limit_) : 0;
        return {track.left, track.top + offset, track.right, track.top + offset + height};
    }

    void set_scroll(int position) {
        const auto next = std::clamp(position, 0, scroll_limit_);
        if (next == scroll_y_) return;
        scroll_y_ = next;
        layout();
    }

    bool start_scroll(POINT point) {
        if (scroll_limit_ <= 0) return false;
        RECT client{};
        GetClientRect(window_, &client);
        const auto track = scrollbar_track(client);
        auto hit_area = track;
        InflateRect(&hit_area, scale(5), 0);
        if (!PtInRect(&hit_area, point)) return false;
        const auto thumb = scrollbar_thumb(track);
        scroll_offset_ = point.y >= thumb.top && point.y < thumb.bottom
            ? point.y - thumb.top : (thumb.bottom - thumb.top) / 2;
        scrolling_ = true;
        SetCapture(window_);
        drag_scroll(point.y);
        return true;
    }

    void drag_scroll(LONG y) {
        RECT client{};
        GetClientRect(window_, &client);
        const auto track = scrollbar_track(client);
        const auto thumb = scrollbar_thumb(track);
        const auto travel = track.bottom - track.top - (thumb.bottom - thumb.top);
        if (travel > 0) {
            set_scroll(MulDiv(y - track.top - scroll_offset_, scroll_limit_, travel));
        }
    }

    static void set_cell(HWND list_view, int index, int column, const std::wstring& text) {
        wchar_t current[160]{};
        ListView_GetItemText(list_view, index, column, current, static_cast<int>(std::size(current)));
        if (text != current) {
            ListView_SetItemText(list_view, index, column, const_cast<wchar_t*>(text.c_str()));
        }
    }

    static void insert_row(HWND list_view, int index, const std::wstring& text) {
        LVITEMW item{};
        item.mask = LVIF_TEXT;
        item.iItem = index;
        item.pszText = const_cast<wchar_t*>(text.c_str());
        if (ListView_InsertItem(list_view, &item) == -1) {
            ui_error("ListView_InsertItem");
        }
    }

    void native_status() const noexcept {
        SetWindowTextW(status_, controller_.watching() ? L"Detecção automática ativa"
                                                       : L"Detecção automática indisponível");
    }

    bool watch_mice(bool enabled) noexcept {
        if (controller_.watching() == enabled) return true;
        try {
            if (enabled) {
                if (controller_.passive_window()) controller_.resume();
                else controller_.start();
            } else {
                controller_.suspend();
            }
            return true;
        } catch (...) {
            return false;
        }
    }

    bool passive_registration_present() const {
        RAWINPUTDEVICE device{};
        UINT count = 1;
        return GetRegisteredRawInputDevices(&device, &count, sizeof(device)) == 1 &&
               device.usUsagePage == 1 && device.usUsage == 2 &&
               device.hwndTarget == controller_.passive_window() &&
               (device.dwFlags & RIDEV_INPUTSINK) != 0;
    }

    static const wchar_t* activity_label(const MouseRow& row, std::uint64_t now) noexcept {
        if (recently_active(row, now)) return L"● Em uso";
        return row.active_at ? L"Identificado" : L"Conectado";
    }

    static bool recently_active(const MouseRow& row, std::uint64_t now) noexcept {
        return row.active_at && now - row.active_at < 1500;
    }

    std::wstring mouse_label(std::size_t index) const {
        return L"Mouse " + std::to_wstring(rows_[index].number);
    }

    std::uint32_t device_color(std::size_t index) const noexcept {
        return cursor_color(rows_[index].number - 1, device_tuning_[index].color);
    }

    void observe_mouse(const RAWINPUT& packet, std::uint64_t now) {
        controller_.accept_mouse_event(packet.header.hDevice, packet.data.mouse, now);
        if (controller_.take_activity_changed()) {
            for (std::size_t index = 0; index < rows_.size() && index < controller_.activity_ms().size(); ++index) {
                rows_[index].active_at = controller_.activity_ms()[index];
            }
        }
    }

    void refresh() {
        inventory_dirty_ = false;
        if (dragging_mouse_ >= 0) cancel_drag();
        close_labels();
        desktop_status_ = diagnose_desktop();
        SetWindowTextW(desktop_, desktop_status_.description.c_str());
        if (controller_.watching()) controller_.refresh();
        auto devices = controller_.devices();
        auto monitors = controller_.monitors();
        controller_.take_inventory_changed();
        controller_.take_activity_changed();
        std::vector<DeviceTuning> tuning(devices.size());
        std::vector<unsigned> dpi_values;
        dpi_values.reserve(monitors.size());
        HMODULE shcore = LoadLibraryW(L"Shcore.dll");
        using DpiForMonitor = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
        const auto get_dpi = shcore
            ? reinterpret_cast<DpiForMonitor>(GetProcAddress(shcore, "GetDpiForMonitor"))
            : nullptr;
        for (const auto& monitor : monitors) {
            UINT dpi_x = 0;
            UINT dpi_y = 0;
            const HMONITOR handle = MonitorFromRect(&monitor.bounds, MONITOR_DEFAULTTONULL);
            const bool known = get_dpi && handle && SUCCEEDED(get_dpi(handle, 0, &dpi_x, &dpi_y));
            dpi_values.push_back(known ? dpi_x : 0);
        }
        if (shcore) {
            FreeLibrary(shcore);
        }
        const int selected = ListView_GetNextItem(mice_, -1, LVNI_SELECTED);
        int next_selected = 0;
        std::vector<MouseRow> rows(devices.size());
        for (std::size_t index = 0; index < devices.size(); ++index) {
            auto& row = rows[index];
            const auto& device = devices[index];
            const auto previous = std::find_if(devices_.begin(), devices_.end(), [&device](const Device& old) {
                return device.path.empty() ? old.handle == device.handle : old.path == device.path;
            });
            const auto old_index = static_cast<std::size_t>(previous - devices_.begin());
            if (previous != devices_.end()) {
                if (device.handle == previous->handle) row = rows_[old_index];
                if (static_cast<int>(old_index) == selected) next_selected = static_cast<int>(index);
            }
            row.number = controller_.device_numbers()[index];
            row.active_at = controller_.activity_ms()[index];
            row.assigned = false;
            row.monitor = monitors.empty() ? 0 : (row.number - 1) % monitors.size();
            const auto saved = profile_settings().devices.find(device.path);
            if (saved != profile_settings().devices.end()) {
                tuning[index] = saved->second.tuning;
                const auto matching = std::find_if(monitors.begin(), monitors.end(),
                    [&saved](const Monitor& monitor) {
                        return monitor_key(monitor) == saved->second.monitor;
                    });
                if (matching != monitors.end()) {
                    row.monitor = static_cast<std::size_t>(matching - monitors.begin());
                    row.assigned = true;
                }
            }
            if (!row.assigned && previous != devices_.end() && rows_[old_index].assigned &&
                rows_[old_index].monitor < monitors_.size()) {
                const auto before = monitor_key(monitors_[rows_[old_index].monitor]);
                const auto found = std::find_if(monitors.begin(), monitors.end(),
                    [&before](const Monitor& monitor) { return monitor_key(monitor) == before; });
                if (found != monitors.end()) {
                    row.monitor = static_cast<std::size_t>(found - monitors.begin());
                    row.assigned = true;
                }
            }
        }
        devices_ = std::move(devices);
        monitors_ = std::move(monitors);
        monitor_dpi_ = std::move(dpi_values);
        rows_ = std::move(rows);
        device_tuning_ = std::move(tuning);
        ListView_DeleteAllItems(mice_);
        ListView_DeleteAllItems(screens_);
        SendMessageW(target_, CB_RESETCONTENT, 0, 0);
        SendMessageW(settings_mouse_, CB_RESETCONTENT, 0, 0);
        for (std::size_t index = 0; index < devices_.size(); ++index) {
            const auto name = mouse_label(index);
            insert_row(mice_, static_cast<int>(index), name);
            SendMessageW(settings_mouse_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        }
        for (std::size_t index = 0; index < monitors_.size(); ++index) {
            const auto name = L"Tela " + std::to_wstring(index + 1);
            SendMessageW(target_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
            const int row = static_cast<int>(index);
            insert_row(screens_, row, name);
            const RECT bounds = monitors_[index].bounds;
            set_cell(screens_, row, 1, std::to_wstring(bounds.right - bounds.left) + L" × " +
                                      std::to_wstring(bounds.bottom - bounds.top));
            set_cell(screens_, row, 2, monitor_dpi_[index]
                                      ? std::to_wstring(MulDiv(static_cast<int>(monitor_dpi_[index]), 100, 96)) + L"%"
                                      : L"—");
            set_cell(screens_, row, 3, coordinates({bounds.left, bounds.top}) +
                                      (monitors_[index].primary ? L" · principal" : L""));
            note(name + L" " + monitors_[index].name + L" · " +
                coordinates({bounds.left, bounds.top}) + L" — " + coordinates({bounds.right, bounds.bottom}));
        }
        if (!devices_.empty()) {
            ListView_SetItemState(mice_, next_selected, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            SendMessageW(settings_mouse_, CB_SETCURSEL, next_selected, 0);
            SendMessageW(target_, CB_SETCURSEL, rows_[static_cast<std::size_t>(next_selected)].monitor, 0);
        }
        note(desktop_status_.description);
        update_rows(GetTickCount64());
        invalidate_map();
        load_selected_device();
        update_buttons();
        show_page();
        InvalidateRect(window_, nullptr, TRUE);
    }

    std::size_t selection(HWND combo_box) const {
        const auto index = SendMessageW(combo_box, CB_GETCURSEL, 0, 0);
        return index == CB_ERR ? 0 : static_cast<std::size_t>(index);
    }

    void assign() {
        const auto source = ListView_GetNextItem(mice_, -1, LVNI_SELECTED);
        if (source < 0 || monitors_.empty()) {
            return;
        }
        associate(static_cast<std::size_t>(source), selection(target_));
    }

    void associate(std::size_t source, std::size_t monitor) {
        if (worker_.joinable() || source >= rows_.size() || monitor >= monitors_.size()) {
            return;
        }
        const Preferences previous = preferences_;
        profile_settings().devices[devices_[source].path].monitor = monitor_key(monitors_[monitor]);
        if (!persist(previous)) {
            return;
        }
        auto& row = rows_[source];
        row.monitor = monitor;
        row.assigned = true;
        row.seen = false;
        note(mouse_label(source) + L" associado à tela " +
             std::to_wstring(monitor + 1));
        SendMessageW(target_, CB_SETCURSEL, monitor, 0);
        update_rows(GetTickCount64());
        invalidate_map();
    }

    void load_selected_device() {
        const int selected = ListView_GetNextItem(mice_, -1, LVNI_SELECTED);
        if (selected < 0 || static_cast<std::size_t>(selected) >= devices_.size()) {
            SetWindowTextW(device_name_, L"");
            return;
        }
        const auto index = static_cast<std::size_t>(selected);
        const auto found = profile_settings().devices.find(devices_[index].path);
        const std::wstring name = found != profile_settings().devices.end() && !found->second.name.empty()
            ? found->second.name : mouse_label(index);
        SetWindowTextW(device_name_, name.c_str());
        SetWindowTextW(sensitivity_, std::to_wstring(device_tuning_[index].sensitivity_milli / 10).c_str());
        SendMessageW(swap_, BM_SETCHECK, device_tuning_[index].swap_buttons ? BST_CHECKED : BST_UNCHECKED, 0);
        const auto color = device_tuning_[index].color;
        WPARAM palette = 0;
        for (std::size_t option = 1; option <= 6; ++option) {
            if (color == cursor_color(option - 1)) {
                palette = option;
                break;
            }
        }
        SendMessageW(color_, CB_SETCURSEL, palette, 0);
    }

    static std::wstring control_text(HWND control) {
        const int length = GetWindowTextLengthW(control);
        std::wstring result(static_cast<std::size_t>(length) + 1, L'\0');
        const int copied = GetWindowTextW(control, result.data(), length + 1);
        result.resize(static_cast<std::size_t>(copied));
        return result;
    }

    void save_device() {
        const int selected = ListView_GetNextItem(mice_, -1, LVNI_SELECTED);
        if (worker_.joinable() || selected < 0 || static_cast<std::size_t>(selected) >= devices_.size()) {
            return;
        }
        const auto index = static_cast<std::size_t>(selected);
        const auto name = control_text(device_name_);
        const auto sensitivity_text = control_text(sensitivity_);
        if (name.empty() || name.size() > 80 || sensitivity_text.empty() ||
            sensitivity_text.find_first_not_of(L"0123456789") != std::wstring::npos ||
            sensitivity_text.size() > 3) {
            SetWindowTextW(status_, L"Informe nome e sensibilidade entre 25% e 400%.");
            return;
        }
        const int percent = std::stoi(sensitivity_text);
        if (percent < 25 || percent > 400) {
            SetWindowTextW(status_, L"Sensibilidade aceita: 25% a 400%.");
            return;
        }
        auto next_color = automatic_color;
        const auto selected_color = selection(color_);
        if (selected_color == 7) {
            std::array<COLORREF, 16> custom{};
            CHOOSECOLORW choice{};
            choice.lStructSize = sizeof(choice);
            choice.hwndOwner = window_;
            const auto old_color = device_tuning_[index].color;
            choice.rgbResult = RGB((old_color >> 16) & 0xFF,
                                   (old_color >> 8) & 0xFF, old_color & 0xFF);
            choice.lpCustColors = custom.data();
            choice.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (!ChooseColorW(&choice)) {
                return;
            }
            next_color = static_cast<std::uint32_t>(GetRValue(choice.rgbResult)) << 16 |
                         static_cast<std::uint32_t>(GetGValue(choice.rgbResult)) << 8 |
                         static_cast<std::uint32_t>(GetBValue(choice.rgbResult));
        } else {
            next_color = selected_color == 0 ? automatic_color
                : cursor_color(selected_color - 1);
        }
        const Preferences previous = preferences_;
        auto& entry = profile_settings().devices[devices_[index].path];
        entry.name = name;
        entry.tuning.sensitivity_milli = percent * 10;
        entry.tuning.swap_buttons = SendMessageW(swap_, BM_GETCHECK, 0, 0) == BST_CHECKED;
        entry.tuning.color = next_color;
        if (!persist(previous)) {
            load_selected_device();
            return;
        }
        device_tuning_[index] = entry.tuning;
        update_rows(GetTickCount64());
        invalidate_map();
        note(L"Preferências salvas para Mouse " + std::to_wstring(index + 1));
        SetWindowTextW(status_, L"Preferências do mouse salvas.");
    }

    void select_profile() {
        if (worker_.joinable()) {
            return;
        }
        const auto selected = selection(profile_);
        if (selected >= preferences_.profiles.size()) {
            return;
        }
        const Preferences previous = preferences_;
        preferences_.selected = selected;
        if (!persist(previous)) {
            SendMessageW(profile_, CB_SETCURSEL, previous.selected, 0);
            return;
        }
        SetWindowTextW(profile_name_, profile_settings().name.c_str());
        rows_.clear();
        devices_.clear();
        refresh();
        note(L"Perfil selecionado · " + profile_settings().name);
    }

    void add_profile() {
        if (worker_.joinable()) {
            return;
        }
        std::wstring name = control_text(profile_name_);
        if (name.empty() || name == profile_settings().name) {
            name = L"Perfil " + std::to_wstring(preferences_.profiles.size() + 1);
        }
        if (name.size() > 80 || preferences_.profiles.size() >= 32) {
            SetWindowTextW(status_, L"Nome de perfil inválido ou limite de perfis atingido.");
            return;
        }
        const Preferences previous = preferences_;
        preferences_.profiles.push_back({name, {}});
        preferences_.selected = preferences_.profiles.size() - 1;
        if (!persist(previous)) {
            return;
        }
        populate_profiles();
        rows_.clear();
        devices_.clear();
        refresh();
        note(L"Perfil criado · " + name);
    }

    void rename_profile() {
        if (worker_.joinable()) {
            return;
        }
        const auto name = control_text(profile_name_);
        if (name.empty() || name.size() > 80) {
            SetWindowTextW(status_, L"Informe um nome de perfil com até 80 caracteres.");
            return;
        }
        const Preferences previous = preferences_;
        profile_settings().name = name;
        if (!persist(previous)) {
            return;
        }
        populate_profiles();
        note(L"Perfil renomeado · " + name);
    }

    void delete_profile() {
        if (worker_.joinable() || preferences_.profiles.size() <= 1) {
            return;
        }
        const Preferences previous = preferences_;
        const auto removed = profile_settings().name;
        preferences_.profiles.erase(preferences_.profiles.begin() +
                                    static_cast<std::ptrdiff_t>(preferences_.selected));
        preferences_.selected = (std::min)(preferences_.selected, preferences_.profiles.size() - 1);
        if (!persist(previous)) {
            return;
        }
        populate_profiles();
        rows_.clear();
        devices_.clear();
        refresh();
        note(L"Perfil excluído · " + removed);
    }

    void begin_drag(const NMLISTVIEW& notification) {
        if (worker_.joinable() || notification.iItem < 0 ||
            static_cast<std::size_t>(notification.iItem) >= rows_.size()) {
            return;
        }
        dragging_mouse_ = notification.iItem;
        SetCapture(window_);
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        SetWindowTextW(status_, L"Solte o mouse sobre a tela desejada.");
    }

    int drag_target(POINT window_position) const {
        if (!map_ || dragging_mouse_ < 0) {
            return -1;
        }
        MapWindowPoints(window_, map_, &window_position, 1);
        return monitor_at(window_position);
    }

    void end_drag(POINT window_position) {
        if (dragging_mouse_ < 0) {
            return;
        }
        const int target = drag_target(window_position);
        const int source = dragging_mouse_;
        dragging_mouse_ = -1;
        hovered_monitor_ = -1;
        ReleaseCapture();
        if (target >= 0) {
            associate(static_cast<std::size_t>(source), static_cast<std::size_t>(target));
        } else {
            SetWindowTextW(status_, L"Associação cancelada.");
        }
        invalidate_map();
    }

    void cancel_drag() {
        if (dragging_mouse_ < 0) {
            return;
        }
        dragging_mouse_ = -1;
        hovered_monitor_ = -1;
        ReleaseCapture();
        invalidate_map();
        SetWindowTextW(status_, L"Associação cancelada.");
    }

    void identify() {
        close_labels();
        for (std::size_t index = 0; index < monitors_.size(); ++index) {
            const auto& monitor = monitors_[index];
            const auto bound = monitor.bounds;
            const int w = (std::min)(static_cast<int>(bound.right - bound.left), scale(244));
            const int h = (std::min)(static_cast<int>(bound.bottom - bound.top), scale(96));
            const auto text = L"Tela " + std::to_wstring(index + 1);
            const HWND label = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                    WS_EX_LAYERED | WS_EX_TRANSPARENT,
                L"STATIC", text.c_str(), WS_POPUP | WS_BORDER | SS_CENTER | SS_CENTERIMAGE,
                bound.left + (bound.right - bound.left - w) / 2,
                bound.top + (bound.bottom - bound.top - h) / 2, w, h, nullptr, nullptr, instance_, nullptr);
            if (!label) {
                ui_error("CreateWindowExW (monitor label)");
            }
            labels_.push_back(label);
            if (!label_font_) {
                label_font_ = CreateFontW(-scale(37), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                    DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
            }
            if (label_font_) {
                SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(label_font_), FALSE);
            }
            if (!SetLayeredWindowAttributes(label, 0, 235, LWA_ALPHA)) {
                ui_error("SetLayeredWindowAttributes");
            }
            ShowWindow(label, SW_SHOWNOACTIVATE);
        }
        labels_until_ = GetTickCount64() + 3000;
    }

    void close_labels() noexcept {
        for (const HWND label : labels_) {
            DestroyWindow(label);
        }
        labels_.clear();
    }

    void start_session(std::size_t selected) {
        if (worker_.joinable()) return;
        if (inventory_dirty_) refresh();
        if (devices_.empty() || monitors_.empty()) {
            return;
        }
        close_labels();
        RunConfig config{modes[selected], smoke_ ? 3u : durations[selected], devices_, monitors_, {}};
        if (config.mode != RunMode::observe) {
            desktop_status_ = diagnose_desktop();
            SetWindowTextW(desktop_, desktop_status_.description.c_str());
            if (!desktop_status_.ready) {
                SetWindowTextW(status_, L"Ativação recusada. Consulte o diagnóstico de desktop.");
                note(L"Ativação recusada · " + desktop_status_.description);
                return;
            }
            if (devices_.size() < 2 ||
                std::any_of(rows_.begin(), rows_.end(), [](const MouseRow& row) { return !row.assigned; })) {
                SetWindowTextW(status_, L"Associe cada coleção de mouse explicitamente antes do ensaio.");
                return;
            }
            if (std::all_of(rows_.begin(), rows_.end(), [this](const MouseRow& row) {
                    return row.monitor == rows_.front().monitor;
                })) {
                SetWindowTextW(status_, L"O ensaio exige mouses associados a pelo menos duas telas.");
                return;
            }
        }
        for (std::size_t index = 0; index < rows_.size(); ++index) {
            const auto& row = rows_[index];
            config.mapping.push_back(row.monitor);
            config.tuning.push_back(device_tuning_[index]);
            config.tuning.back().color = device_color(index);
        }
        for (std::size_t index = 0; index < rows_.size(); ++index) {
            rows_[index].seen = false;
            note(mouse_label(index) + L" → Tela " + std::to_wstring(rows_[index].monitor + 1) +
                 L" · origem no log " + std::to_wstring(index + 1));
        }
        note(std::wstring(L"Modo solicitado · ") + mode_names[selected]);
        // Raw Input allows one recipient per mouse usage in this process.
        if (!watch_mice(false)) {
            SetWindowTextW(status_, L"Não foi possível trocar a captura de entrada.");
            return;
        }
        stop_ = false;
        done_ = false;
        last_hooks_ = {};
        running_mode_ = config.mode;
        starting_ = true;
        failed_session_ = false;
        last_stop_message_.clear();
        SetWindowTextW(status_, L"Preparando a sessão…");
        try {
            worker_ = std::thread([this, config = std::move(config)] { run_worker(config); });
        } catch (...) {
            starting_ = false;
            watch_mice(true);
            throw;
        }
        update_buttons();
    }

    void run_worker(const RunConfig& config) noexcept {
        try {
            worker_outcome_ = run_session(config, stop_, [this](RunEvent event) { trace_.add(std::move(event)); });
        } catch (...) {
            worker_outcome_ = 1;
            try {
                RunEvent failure;
                failure.kind = EventKind::error;
                failure.message = L"Falha inesperada na thread de captura.";
                trace_.add(std::move(failure));
            } catch (...) {
                // Recovery cannot depend on the diagnostic log accepting new data.
            }
        }
        done_ = true;
    }

    void restore() {
        const bool already_requested = stop_.exchange(true);
        if (worker_.joinable() && !already_requested) {
            note(L"Restauração solicitada na janela.");
        }
        if (worker_.joinable()) {
            SetWindowTextW(status_, L"Restaurando entrada nativa…");
        } else {
            native_status();
        }
    }

    void update_buttons() const {
        const bool idle = !worker_.joinable();
        EnableWindow(refresh_, idle);
        EnableWindow(mode_, idle);
        EnableWindow(start_, idle && !devices_.empty() && !monitors_.empty());
        EnableWindow(quick_, !idle || (!devices_.empty() && !monitors_.empty()));
        SetWindowTextW(quick_, idle ? L"Mostrar cursores" : L"Parar");
        EnableWindow(identify_, idle && !monitors_.empty());
        EnableWindow(target_, idle && !devices_.empty() && !monitors_.empty());
        EnableWindow(assign_, idle && !devices_.empty() && !monitors_.empty());
        EnableWindow(export_, idle);
        EnableWindow(profile_, idle);
        EnableWindow(profile_name_, idle);
        EnableWindow(settings_mouse_, idle && !devices_.empty());
        EnableWindow(add_profile_, idle);
        EnableWindow(rename_profile_, idle);
        EnableWindow(delete_profile_, idle && preferences_.profiles.size() > 1);
        EnableWindow(device_name_, idle && !devices_.empty());
        EnableWindow(sensitivity_, idle && !devices_.empty());
        EnableWindow(swap_, idle && !devices_.empty());
        EnableWindow(color_, idle && !devices_.empty());
        EnableWindow(save_device_, idle && !devices_.empty());
        EnableWindow(theme_, idle);
        EnableWindow(startup_, idle && !smoke_);
    }

    void update_rows(std::uint64_t now) const {
        for (std::size_t index = 0; index < rows_.size(); ++index) {
            const auto& data = rows_[index];
            const int row = static_cast<int>(index);
            const auto named = profile_settings().devices.find(devices_[index].path);
            const auto name = named == profile_settings().devices.end() ? L"" : named->second.name;
            set_cell(mice_, row, 0, page_ == Page::overview && !name.empty() ? name : mouse_label(index));
            set_cell(mice_, row, 2, monitors_.empty() ? L"—" : L"Tela " + std::to_wstring(data.monitor + 1) +
                                                           (data.assigned ? L"" : L" · auto"));
            set_cell(mice_, row, 7, activity_label(data, now));
            if (page_ != Page::diagnostics) continue;
            set_cell(mice_, row, 1, name.empty() ? L"—" : name);
            set_cell(mice_, row, 3, data.seen ? coordinates(data.position) : L"—");
            set_cell(mice_, row, 4, std::to_wstring(data.movements));
            set_cell(mice_, row, 5, std::to_wstring(data.buttons));
            set_cell(mice_, row, 6, std::to_wstring(data.wheels));
        }
    }

    void note(std::wstring text) {
        RunEvent marker;
        marker.kind = EventKind::step_marker;
        marker.message = std::move(text);
        trace_.add(std::move(marker));
    }

    void update_step() {
        const auto step = selection(steps_);
        SetWindowTextW(instructions_, diagnostic_steps[step].instructions);
        update_verdict();
    }

    void update_verdict() const {
        const auto step = selection(steps_);
        if (begun_[step]) {
            const std::wstring text = L"Em teste\r\n" + count_summary(totals_, baselines_[step]);
            SetWindowTextW(result_, text.c_str());
        } else {
            const auto& result = verdicts_[step];
            SetWindowTextW(result_, result.empty() ? L"Não executado · marque o início da etapa"
                                                    : result.c_str());
        }
    }

    void begin_step() {
        consume();
        const auto step = selection(steps_);
        baselines_[step] = totals_;
        begun_[step] = true;
        note(L"Início da etapa " + std::to_wstring(step + 1) + L" · " + diagnostic_steps[step].title);
        native_known_ = false;
        update_verdict();
    }

    void verdict(const wchar_t* status) {
        consume();
        const auto step = selection(steps_);
        if (!begun_[step]) {
            SetWindowTextW(result_, L"Marque o início para registrar a etapa e seus contadores.");
            return;
        }
        begun_[step] = false;
        const auto summary = count_summary(totals_, baselines_[step]);
        verdicts_[step] = std::wstring(status) + L" (operador)\r\n" + summary;
        note(L"Etapa " + std::to_wstring(step + 1) + L" · " + status + L" (operador) · " + summary);
        update_verdict();
    }

    void hook_totals(const RunEvent& event) {
        const auto add_delta = [this](std::uint64_t Counts::*counter, std::uint64_t value) {
            auto& previous = last_hooks_.*counter;
            if (value >= previous) {
                totals_.*counter += value - previous;
                previous = value;
            }
        };
        add_delta(&Counts::blocked, event.blocked);
        add_delta(&Counts::blocked_movement, event.blocked_movement);
        add_delta(&Counts::blocked_button, event.blocked_button);
        add_delta(&Counts::blocked_wheel, event.blocked_wheel);
        add_delta(&Counts::ack, event.acknowledged);
    }

    void use(const RunEvent& event) {
        switch (event.kind) {
        case EventKind::started:
            starting_ = false;
            started_ms_ = GetTickCount64();
            native_known_ = false;
            if (smoke_) {
                smoke_started_ = true;
            }
            break;
        case EventKind::mapped_position:
            totals_.submitted += event.submitted;
            if (event.device < rows_.size()) {
                rows_[event.device].position = event.position;
                rows_[event.device].seen = true;
            }
            break;
        case EventKind::stopped:
            hook_totals(event);
            peak_overlay_ms_ = (std::max)(peak_overlay_ms_, event.peak_overlay_ms);
            peak_send_ms_ = (std::max)(peak_send_ms_, event.peak_send_ms);
            last_stop_message_ = event.message;
            break;
        case EventKind::error:
            failed_session_ = true;
            last_stop_message_ = event.message;
            break;
        case EventKind::hooks:
            hook_totals(event);
            peak_overlay_ms_ = (std::max)(peak_overlay_ms_, event.peak_overlay_ms);
            peak_send_ms_ = (std::max)(peak_send_ms_, event.peak_send_ms);
            break;
        case EventKind::packet: {
            ++totals_.raw;
            totals_.submitted += event.submitted;
            totals_.discard += event.disposition == Disposition::discarded ? 1 : 0;
            const bool buttons = (event.frame.down | event.frame.up) != 0;
            const bool wheel = event.frame.wheel || event.frame.horizontal_wheel;
            const bool moved = event.raw_movement || event.frame.moved;
            totals_.movement += moved ? 1 : 0;
            totals_.click += buttons ? 1 : 0;
            totals_.wheel += wheel ? 1 : 0;
            if (event.device < rows_.size()) {
                auto& row = rows_[event.device];
                row.position = event.position;
                row.seen = true;
                row.movements += moved ? 1 : 0;
                row.buttons += buttons ? 1 : 0;
                row.wheels += wheel ? 1 : 0;
                if (moved || buttons || wheel) {
                    row.active_at = event.time_ms;
                }
            }
            break;
        }
        default:
            break;
        }
    }

    void add_feed(const std::wstring& line) const {
        while (SendMessageW(events_, LB_GETCOUNT, 0, 0) >= 120) {
            SendMessageW(events_, LB_DELETESTRING, 0, 0);
        }
        SendMessageW(events_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }

    void consume() {
        auto latest = trace_.read(read_sequence_);
        if (latest.first > read_sequence_) {
            count_gap_ = true;
            add_feed(L"A interface perdeu pacotes na janela de log. Os contadores são parciais.");
        }
        read_sequence_ = latest.next;
        if (latest.events.empty()) {
            return;
        }

        std::vector<const RunEvent*> visible;
        for (const auto& event : latest.events) {
            use(event);
            if (event.kind != EventKind::hooks && event.kind != EventKind::native_position &&
                event.kind != EventKind::mapped_position) {
                visible.push_back(&event);
            }
        }
        const auto recent = visible.size() > 20 ? visible.size() - 20 : 0;
        if (recent != 0) {
            add_feed(L"… " + std::to_wstring(recent) + L" eventos adicionais no CSV, sujeitos à retenção");
        }
        for (std::size_t index = recent; index < visible.size(); ++index) {
            add_feed(describe_event(*visible[index]));
        }
        SendMessageW(events_, LB_SETTOPINDEX,
            static_cast<WPARAM>((std::max)(LRESULT{0}, SendMessageW(events_, LB_GETCOUNT, 0, 0) - 1)), 0);
    }

    void sample_native() {
        POINT native{};
        if (GetCursorPos(&native)) {
            if (!native_known_ || native.x != native_position_.x || native.y != native_position_.y) {
                native_known_ = true;
                native_position_ = {native.x, native.y};
                if (worker_.joinable()) {
                    RunEvent sample;
                    sample.kind = EventKind::native_position;
                    sample.position = native_position_;
                    trace_.add(std::move(sample));
                }
            }
        } else {
            native_known_ = false;
        }
        const auto where = native_known_ ? coordinates(native_position_) : L"indisponível";
        const auto text = L"Nativo " + where + L"  |  " + count_summary(totals_, {}) +
                          (count_gap_ ? L"  |  contagem parcial" : L"") +
                          L"\r\nHook sem origem — mov " + std::to_wstring(totals_.blocked_movement) +
                          L" · bot " + std::to_wstring(totals_.blocked_button) +
                          L" · roda " + std::to_wstring(totals_.blocked_wheel) +
                          L"\r\nPicos internos: pacote→overlay " +
                          std::to_wstring(peak_overlay_ms_).substr(0, 5) + L" ms · SendInput " +
                          std::to_wstring(peak_send_ms_).substr(0, 5) + L" ms";
        if (control_text(native_) != text) {
            SetWindowTextW(native_, text.c_str());
        }
    }

    void tick() {
        consume();
        controller_.poll();
        if (controller_.watching() && controller_.take_inventory_changed()) inventory_dirty_ = true;
        if (controller_.watching()) controller_.take_activity_changed();
        if (controller_.watching() && !inventory_dirty_ &&
            controller_.devices().size() == rows_.size()) {
            for (std::size_t index = 0; index < rows_.size(); ++index) {
                rows_[index].active_at = controller_.activity_ms()[index];
            }
        }
        const auto now = GetTickCount64();
        if (!labels_.empty() && now >= labels_until_) {
            close_labels();
        }
        if (worker_.joinable() && done_) {
            worker_.join();
            consume();
            starting_ = false;
            const auto text = last_stop_message_.empty()
                ? std::wstring(worker_outcome_ != 0 ? L"Sessão recusada ou interrompida" : L"Sessão encerrada")
                : last_stop_message_;
            SetWindowTextW(status_, (L"Entrada nativa · " + text).c_str());
            update_buttons();
            if (!closing_) {
                const bool resumed = watch_mice(true);
                refresh();
                if (!resumed) native_status();
                if (smoke_ && (!resumed || !passive_registration_present())) worker_outcome_ = 1;
            }
            if (smoke_) {
                verdict(L"Bloqueado");
                save_csv(std::filesystem::path(L"smoke-diagnostic.csv"));
                DestroyWindow(window_);
                return;
            }
            if (closing_) {
                DestroyWindow(window_);
                return;
            }
        } else if (worker_.joinable() && !stop_ && !starting_ && !failed_session_) {
            if (running_mode_ == RunMode::observe) {
                const std::wstring status = L"Observação ativa · entrada nativa disponível";
                if (control_text(status_) != status) SetWindowTextW(status_, status.c_str());
            } else {
                const std::uint64_t limit = running_mode_ == RunMode::suppression ? 10 : 60;
                const auto elapsed = (now - started_ms_) / 1000;
                const auto status = L"Ensaio ativo · " + std::to_wstring(limit > elapsed ? limit - elapsed : 0) +
                                    L" s · Ctrl+Alt+F10 restaura a entrada";
                if (control_text(status_) != status) SetWindowTextW(status_, status.c_str());
            }
        }
        if (!worker_.joinable() && inventory_dirty_) refresh();
        if (smoke_) {
            if (smoke_started_ && now - started_ms_ >= 400) {
                restore();
            }
            if (now >= smoke_until_) {
                DestroyWindow(window_);
                return;
            }
        }
        if (worker_.joinable() || page_ == Page::diagnostics) sample_native();
        update_rows(now);
        if (worker_.joinable()) {
            invalidate_map();
        }
        update_verdict();
    }

    void export_csv() {
        std::array<wchar_t, 4096> path{};
        const std::wstring suggestion = L"mousesplit-diagnostico.csv";
        std::copy(suggestion.begin(), suggestion.end(), path.begin());
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = window_;
        dialog.lpstrFilter = L"Diagnóstico CSV (*.csv)\0*.csv\0\0";
        dialog.lpstrFile = path.data();
        dialog.nMaxFile = static_cast<DWORD>(path.size());
        dialog.lpstrDefExt = L"csv";
        dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&dialog)) {
            if (CommDlgExtendedError()) {
                ui_error("GetSaveFileNameW");
            }
            return;
        }
        save_csv(std::filesystem::path(path.data()));
        SetWindowTextW(status_, L"Diagnóstico CSV exportado.");
    }

    void save_csv(const std::filesystem::path& path) {
        auto snapshot = trace_.read(0);
        for (std::size_t step = 0; step < verdicts_.size(); ++step) {
            if (!verdicts_[step].empty()) {
                RunEvent marker;
                marker.kind = EventKind::step_marker;
                marker.time_ms = GetTickCount64();
                marker.message = L"Resumo · etapa " + std::to_wstring(step + 1) + L" · " + verdicts_[step];
                snapshot.events.push_back(std::move(marker));
            }
        }
        export_diagnostic_csv(path, snapshot);
    }

    void command(int id, int notification) {
        if (id == steps_id && notification == CBN_SELCHANGE) {
            update_step();
        } else if (id == settings_mouse_id && notification == CBN_SELCHANGE) {
            const auto mouse = selection(settings_mouse_);
            if (mouse < devices_.size()) {
                ListView_SetItemState(mice_, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
                ListView_SetItemState(mice_, static_cast<int>(mouse), LVIS_SELECTED | LVIS_FOCUSED,
                                      LVIS_SELECTED | LVIS_FOCUSED);
            }
        } else if (id == profile_id && notification == CBN_SELCHANGE) {
            select_profile();
        } else if (id == theme_id && notification == CBN_SELCHANGE) {
            const Preferences previous = preferences_;
            preferences_.theme = static_cast<Theme>(selection(theme_));
            if (persist(previous)) {
                apply_theme();
            } else {
                SendMessageW(theme_, CB_SETCURSEL, static_cast<WPARAM>(previous.theme), 0);
            }
        } else if (id == startup_id && notification == BN_CLICKED && !smoke_) {
            const bool enabled = SendMessageW(startup_, BM_GETCHECK, 0, 0) == BST_CHECKED;
            try {
                set_start_with_windows(enabled);
                note(enabled ? L"Início com Windows ativado." : L"Início com Windows desativado.");
            } catch (const std::system_error& error) {
                SendMessageW(startup_, BM_SETCHECK, enabled ? BST_UNCHECKED : BST_CHECKED, 0);
                const auto status = L"Falha ao alterar o início com Windows (código " +
                    std::to_wstring(error.code().value()) + L").";
                SetWindowTextW(status_, status.c_str());
                note(status);
            } catch (const std::exception&) {
                SendMessageW(startup_, BM_SETCHECK, enabled ? BST_UNCHECKED : BST_CHECKED, 0);
                SetWindowTextW(status_, L"Não foi possível alterar o início com Windows.");
                note(L"Falha ao alterar o início com Windows.");
            }
        } else if (notification == BN_CLICKED) {
            switch (id) {
            case refresh_id:
                if (!worker_.joinable()) {
                    watch_mice(true);
                    native_status();
                    refresh();
                }
                break;
            case identify_id: if (!worker_.joinable()) identify(); break;
            case assign_id: if (!worker_.joinable()) assign(); break;
            case start_id: start_session(selection(mode_)); break;
            case quick_id: if (worker_.joinable()) restore(); else start_session(0); break;
            case stop_id: restore(); break;
            case begin_id: begin_step(); break;
            case pass_id: verdict(L"Aprovado"); break;
            case fail_id: verdict(L"Reprovado"); break;
            case blocked_id: verdict(L"Bloqueado"); break;
            case export_id: if (!worker_.joinable()) export_csv(); break;
            case save_device_id: save_device(); break;
            case add_profile_id: add_profile(); break;
            case rename_profile_id: rename_profile(); break;
            case delete_profile_id: delete_profile(); break;
            case overview_page_id: switch_page(Page::overview); break;
            case settings_page_id: switch_page(Page::settings); break;
            case diagnostics_page_id: switch_page(Page::diagnostics); break;
            }
        }
    }

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) noexcept {
        if (message == WM_NCCREATE) {
            const auto& creation = *reinterpret_cast<const CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(window, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(creation.lpCreateParams));
        }
        auto* self = reinterpret_cast<DiagnosticWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) {
            return DefWindowProcW(window, message, wp, lp);
        }
        try {
            switch (message) {
            case WM_PAINT:
                self->draw_shell(window);
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_DRAWITEM: {
                const auto& draw = *reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
                switch (draw.CtlType) {
                case ODT_BUTTON: self->draw_button(draw); return TRUE;
                case ODT_COMBOBOX: self->draw_combo_item(draw); return TRUE;
                case ODT_LISTVIEW: self->draw_list_row(draw); return TRUE;
                }
                break;
            }
            case WM_MEASUREITEM: {
                auto& item = *reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
                if (item.CtlType == ODT_COMBOBOX || item.CtlType == ODT_LISTVIEW) {
                    item.itemHeight = static_cast<UINT>(self->scale(31));
                    return TRUE;
                }
                break;
            }
            case WM_CTLCOLORSTATIC: {
                const auto child = reinterpret_cast<HWND>(lp);
                if (child == self->desktop_ || child == self->instructions_) {
                    const auto dc = reinterpret_cast<HDC>(wp);
                    SetTextColor(dc, self->palette_.text);
                    SetBkColor(dc, self->palette_.field);
                    return reinterpret_cast<LRESULT>(self->input_brush_);
                }
                const auto dc = reinterpret_cast<HDC>(wp);
                SetTextColor(dc, child == self->status_ ? self->palette_.text : self->palette_.muted);
                SetBkColor(dc, self->palette_.panel);
                return reinterpret_cast<LRESULT>(self->panel_brush_);
            }
            case WM_CTLCOLORBTN:
                return reinterpret_cast<LRESULT>(self->panel_brush_);
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX:
                if (self->input_brush_) {
                    const HDC dc = reinterpret_cast<HDC>(wp);
                    SetTextColor(dc, self->palette_.text);
                    SetBkColor(dc, self->palette_.field);
                    return reinterpret_cast<LRESULT>(self->input_brush_);
                }
                break;
            case WM_SYSCOLORCHANGE:
            case WM_SETTINGCHANGE:
                if (self->input_brush_) {
                    self->apply_theme();
                }
                break;
            case WM_SIZE:
                if (wp == SIZE_MINIMIZED && self->tray_available_) {
                    ShowWindow(window, SW_HIDE);
                    return 0;
                }
                self->layout();
                return 0;
            case WM_GETMINMAXINFO: {
                auto& limits = *reinterpret_cast<MINMAXINFO*>(lp);
                const RECT area = self->work_area();
                limits.ptMinTrackSize = {
                    (std::min)(area.right - area.left, static_cast<LONG>(self->scale(930))),
                    (std::min)(area.bottom - area.top, static_cast<LONG>(self->scale(545))),
                };
                return 0;
            }
            case WM_VSCROLL:
                if (lp == 0) {
                    self->scroll(LOWORD(wp));
                    return 0;
                }
                break;
            case WM_MOUSEWHEEL:
                self->scroll(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? SB_LINEUP : SB_LINEDOWN);
                return 0;
            case WM_DPICHANGED: {
                self->dpi_ = HIWORD(wp);
                if (!self->children_.empty()) {
                    self->set_font();
                }
                const auto& bounds = *reinterpret_cast<const RECT*>(lp);
                SetWindowPos(window, nullptr, bounds.left, bounds.top, bounds.right - bounds.left,
                             bounds.bottom - bounds.top, SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }
            case WM_COMMAND:
                self->command(LOWORD(wp), HIWORD(wp));
                return 0;
            case WM_MOUSEMOVE:
                if (self->scrolling_) {
                    self->drag_scroll(GET_Y_LPARAM(lp));
                    return 0;
                }
                if (self->dragging_mouse_ >= 0) {
                    const POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                    const int target = self->drag_target(at);
                    if (target != self->hovered_monitor_) {
                        self->hovered_monitor_ = target;
                        self->invalidate_map();
                    }
                    return 0;
                }
                break;
            case WM_LBUTTONDOWN:
                if (self->start_scroll({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)})) return 0;
                break;
            case WM_LBUTTONUP:
                if (self->scrolling_) {
                    self->scrolling_ = false;
                    ReleaseCapture();
                    return 0;
                }
                if (self->dragging_mouse_ >= 0) {
                    self->end_drag({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
                    return 0;
                }
                break;
            case WM_CAPTURECHANGED:
                self->scrolling_ = false;
                if (self->dragging_mouse_ >= 0) {
                    self->dragging_mouse_ = -1;
                    self->hovered_monitor_ = -1;
                    self->invalidate_map();
                }
                return 0;
            case WM_NOTIFY: {
                const auto& note = *reinterpret_cast<const NMHDR*>(lp);
                if (note.hwndFrom == self->mice_ && note.code == LVN_BEGINDRAG) {
                    self->begin_drag(*reinterpret_cast<const NMLISTVIEW*>(lp));
                    return 0;
                }
                if (note.hwndFrom == self->mice_ && note.code == LVN_GETINFOTIPW) {
                    auto& tip = *reinterpret_cast<NMLVGETINFOTIPW*>(lp);
                    if (tip.iItem >= 0 && static_cast<std::size_t>(tip.iItem) < self->devices_.size()) {
                        const auto& path = self->devices_[static_cast<std::size_t>(tip.iItem)].path;
                        wcsncpy_s(tip.pszText, static_cast<std::size_t>(tip.cchTextMax),
                                  path.c_str(), _TRUNCATE);
                    }
                    return 0;
                }
                if (note.hwndFrom == self->mice_ && note.code == LVN_ITEMCHANGED) {
                    const int selected = ListView_GetNextItem(self->mice_, -1, LVNI_SELECTED);
                    if (selected >= 0 && static_cast<std::size_t>(selected) < self->rows_.size()) {
                        SendMessageW(self->settings_mouse_, CB_SETCURSEL, selected, 0);
                        if (!self->monitors_.empty()) {
                            SendMessageW(self->target_, CB_SETCURSEL,
                                self->rows_[static_cast<std::size_t>(selected)].monitor, 0);
                        }
                        self->load_selected_device();
                    }
                }
                break;
            }
            case WM_TIMER:
                if (wp == ui_timer) {
                    self->tick();
                    return 0;
                }
                break;
            case tray_message:
                self->tray_action(lp);
                return 0;
            case WM_CLOSE:
                if (self->worker_.joinable()) {
                    self->closing_ = true;
                    self->restore();
                } else {
                    DestroyWindow(window);
                }
                return 0;
            case WM_QUERYENDSESSION:
                self->stop_ = true;
                return TRUE;
            case WM_DESTROY:
                self->stop_ = true;
                self->watch_mice(false);
                self->remove_tray();
                PostQuitMessage(self->smoke_ && (!self->smoke_started_ || self->worker_outcome_ != 0 ||
                    self->totals_.blocked || self->totals_.submitted) ? 1 : 0);
                return 0;
            }
        } catch (...) {
            self->stop_ = true;
            self->close_labels();
            if (self->smoke_) {
                self->worker_outcome_ = 1;
                DestroyWindow(window);
            } else {
                SetWindowTextW(self->status_, L"Falha de diagnóstico. A sessão ativa será encerrada.");
            }
        }
        if (self->taskbar_created_ && message == self->taskbar_created_) {
            self->tray_available_ = false;
            self->add_tray();
            return 0;
        }
        return DefWindowProcW(window, message, wp, lp);
    }

    HINSTANCE instance_;
    bool smoke_;
    InputController controller_;
    bool closing_ = false;
    bool starting_ = false;
    bool failed_session_ = false;
    bool smoke_started_ = false;
    bool native_known_ = false;
    bool count_gap_ = false;
    bool inventory_dirty_ = false;
    UINT dpi_ = 96;
    int scroll_y_ = 0;
    int scroll_limit_ = 0;
    int scroll_offset_ = 0;
    bool scrolling_ = false;
    HWND window_ = nullptr;
    HFONT font_ = nullptr;
    HFONT label_font_ = nullptr;
    HFONT section_font_ = nullptr;
    HFONT heading_font_ = nullptr;
    HFONT detail_font_ = nullptr;
    HIMAGELIST row_images_ = nullptr;
    HBRUSH theme_brush_ = nullptr;
    HBRUSH input_brush_ = nullptr;
    HBRUSH panel_brush_ = nullptr;
    bool tray_available_ = false;
    UINT taskbar_created_ = 0;
    HWND status_ = nullptr;
    HWND desktop_ = nullptr;
    HWND refresh_ = nullptr;
    HWND identify_ = nullptr;
    HWND mode_ = nullptr;
    HWND start_ = nullptr;
    HWND quick_ = nullptr;
    HWND stop_button_ = nullptr;
    HWND mice_ = nullptr;
    HWND map_ = nullptr;
    HWND screens_ = nullptr;
    HWND target_ = nullptr;
    HWND assign_ = nullptr;
    HWND native_ = nullptr;
    HWND steps_ = nullptr;
    HWND instructions_ = nullptr;
    HWND begin_ = nullptr;
    HWND pass_ = nullptr;
    HWND fail_ = nullptr;
    HWND blocked_ = nullptr;
    HWND result_ = nullptr;
    HWND events_ = nullptr;
    HWND export_ = nullptr;
    HWND profile_ = nullptr;
    HWND profile_name_ = nullptr;
    HWND add_profile_ = nullptr;
    HWND rename_profile_ = nullptr;
    HWND delete_profile_ = nullptr;
    HWND settings_mouse_ = nullptr;
    HWND device_name_ = nullptr;
    HWND sensitivity_ = nullptr;
    HWND swap_ = nullptr;
    HWND color_ = nullptr;
    HWND save_device_ = nullptr;
    HWND theme_ = nullptr;
    HWND startup_ = nullptr;
    Page page_ = Page::overview;
    ui::Palette palette_ = ui::colors(false);
    std::array<HWND, 3> navigation_{};
    std::vector<HWND> children_;
    std::vector<HWND> labels_;
    std::vector<Device> devices_;
    std::vector<Monitor> monitors_;
    std::vector<unsigned> monitor_dpi_;
    std::vector<DeviceTuning> device_tuning_;
    Preferences preferences_;
    std::filesystem::path preferences_path_;
    std::wstring preferences_status_;
    bool preferences_available_ = false;
    int dragging_mouse_ = -1;
    int hovered_monitor_ = -1;
    std::vector<MouseRow> rows_;
    std::array<Counts, diagnostic_steps.size()> baselines_{};
    std::array<bool, diagnostic_steps.size()> begun_{};
    std::array<std::wstring, diagnostic_steps.size()> verdicts_{};
    DesktopStatus desktop_status_;
    DiagnosticLog trace_;
    Counts totals_;
    Point native_position_{};
    std::thread worker_;
    std::atomic_bool stop_{false};
    std::atomic_bool done_{false};
    std::atomic_int worker_outcome_{1};
    RunMode running_mode_ = RunMode::observe;
    std::wstring last_stop_message_;
    std::uint64_t read_sequence_ = 0;
    std::uint64_t started_ms_ = 0;
    std::uint64_t labels_until_ = 0;
    std::uint64_t smoke_until_ = 0;
    Counts last_hooks_;
    double peak_overlay_ms_ = 0;
    double peak_send_ms_ = 0;
};

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE, _In_ PWSTR command_line, _In_ int show) {
    const bool smoke = std::wstring(command_line) == L"--smoke";
    try {
        DiagnosticWindow app(instance, smoke);
        return app.run(show);
    } catch (const std::exception& exception) {
        if (smoke) {
            std::fprintf(stderr, "GUI smoke: %s\n", exception.what());
        } else {
            MessageBoxA(nullptr, exception.what(), "MouseSplit", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
