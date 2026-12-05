// Isolated Win32 message-routing experiment. Creates only windows owned by
// this process and never installs a hook or injects system input.
#include <windows.h>

#include <cstdio>
#include <stdexcept>
#include <string>
#include <system_error>

namespace {

struct Selection {
    DWORD first = 0;
    DWORD last = 0;
};

struct Window {
    HWND frame = nullptr;
    HWND edit = nullptr;
};

[[noreturn]] void fail(const char* operation) {
    const DWORD error = GetLastError();
    throw std::system_error(static_cast<int>(error ? error : ERROR_GEN_FAILURE),
                            std::system_category(), operation);
}

LRESULT CALLBACK frame_proc(HWND window, UINT message, WPARAM first, LPARAM second) {
    if (message == WM_CLOSE) {
        DestroyWindow(window);
        return 0;
    }
    return DefWindowProcW(window, message, first, second);
}

Window make_window(HINSTANCE instance, const wchar_t* title, int x) {
    Window window;
    std::wstring content = L"alpha bravo charlie delta echo\r\none two three four five\r\n";
    for (int line = 0; line < 80; ++line) {
        content += L"record " + std::to_wstring(line) + L" for independent scroll\r\n";
    }
    window.frame = CreateWindowExW(WS_EX_NOACTIVATE, L"MouseSplit.MultiplexExperiment",
                                    title, WS_OVERLAPPEDWINDOW, x, 100, 420, 260,
                                    nullptr, nullptr, instance, nullptr);
    if (!window.frame) {
        fail("CreateWindowExW(frame)");
    }
    window.edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", content.c_str(),
                                  WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL |
                                      ES_NOHIDESEL | WS_VSCROLL,
                                  12, 12, 380, 200, window.frame, nullptr, instance, nullptr);
    if (!window.edit) {
        DestroyWindow(window.frame);
        fail("CreateWindowExW(edit)");
    }
    ShowWindow(window.frame, SW_SHOWNOACTIVATE);
    UpdateWindow(window.frame);
    return window;
}

Selection selection(HWND edit) {
    Selection result;
    SendMessageW(edit, EM_GETSEL, reinterpret_cast<WPARAM>(&result.first),
                 reinterpret_cast<LPARAM>(&result.last));
    return result;
}

POINT character_point(HWND edit, WPARAM index) {
    const LRESULT packed = SendMessageW(edit, EM_POSFROMCHAR, index, 0);
    const POINT point{static_cast<SHORT>(LOWORD(packed)), static_cast<SHORT>(HIWORD(packed))};
    if (point.x < 0 || point.y < 0) {
        throw std::runtime_error("EM_POSFROMCHAR did not return a visible character");
    }
    return point;
}

void mouse(HWND edit, UINT message, WPARAM buttons, POINT point) {
    SendMessageW(edit, message, buttons, MAKELPARAM(point.x, point.y));
}

void print_selection(const char* stage, HWND edit) {
    const auto value = selection(edit);
    std::printf("%s,%lu,%lu\n", stage, value.first, value.last);
}

}  // namespace

int run() {
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = frame_proc;
    cls.lpszClassName = L"MouseSplit.MultiplexExperiment";
    if (!RegisterClassW(&cls)) {
        fail("RegisterClassW");
    }
    Window first{};
    Window second{};
    try {
        first = make_window(instance, L"Experiment A", 100);
        second = make_window(instance, L"Experiment B", 560);
        if (!first.frame || !first.edit || !second.frame || !second.edit) {
            throw std::runtime_error("Window initialization incomplete");
        }

        // Control-specific messages change independent document state without
        // requiring the global cursor. This is an explicit cooperation path.
        SendMessageW(first.edit, EM_SETSEL, 0, 5);
        SendMessageW(second.edit, EM_SETSEL, 6, 11);
        const auto own_a = selection(first.edit);
        const auto own_b = selection(second.edit);
        if (own_a.first != 0 || own_a.last != 5 ||
            own_b.first != 6 || own_b.last != 11) {
            throw std::runtime_error("Independent EM_SETSEL failed");
        }
        std::puts("stage,first,last");
        print_selection("cooperative_A", first.edit);
        print_selection("cooperative_B", second.edit);

        // Send mouse messages directly to two standard EDIT controls. The
        // resulting caret and capture state must be measured, not presumed.
        const POINT a_start = character_point(first.edit, 0);
        const POINT a_end = character_point(first.edit, 12);
        const POINT b_start = character_point(second.edit, 6);
        const POINT b_end = character_point(second.edit, 18);
        const HWND focus_before = GetFocus();

        mouse(first.edit, WM_LBUTTONDOWN, MK_LBUTTON, a_start);
        const HWND capture_after_a = GetCapture();
        mouse(second.edit, WM_LBUTTONDOWN, MK_LBUTTON, b_start);
        const HWND capture_after_b = GetCapture();
        mouse(first.edit, WM_MOUSEMOVE, MK_LBUTTON, a_end);
        mouse(second.edit, WM_MOUSEMOVE, MK_LBUTTON, b_end);
        print_selection("drag_A_after_B_down", first.edit);
        print_selection("drag_B_after_B_down", second.edit);
        mouse(first.edit, WM_LBUTTONUP, 0, a_end);
        const HWND capture_after_a_up = GetCapture();
        mouse(second.edit, WM_LBUTTONUP, 0, b_end);
        const HWND capture_after_b_up = GetCapture();
        const HWND focus_after = GetFocus();
        std::printf("capture_after_A,%d,%d\n", capture_after_a == first.edit,
                    capture_after_a == second.edit);
        std::printf("capture_after_B,%d,%d\n", capture_after_b == first.edit,
                    capture_after_b == second.edit);
        std::printf("capture_after_A_up,%d,%d\n", capture_after_a_up == first.edit,
                    capture_after_a_up == second.edit);
        std::printf("capture_after_B_up,%d,%d\n", capture_after_b_up == first.edit,
                    capture_after_b_up == second.edit);
        std::printf("focus_before,%d,%d\n", focus_before == first.edit,
                    focus_before == second.edit);
        std::printf("focus_after,%d,%d\n", focus_after == first.edit,
                    focus_after == second.edit);
        print_selection("drag_A_final", first.edit);
        print_selection("drag_B_final", second.edit);

        // A program that knows these controls can scroll each with an explicit
        // command. Measure the controls' own first-visible-line values.
        for (int line = 0; line < 2; ++line) {
            SendMessageW(first.edit, WM_VSCROLL, SB_LINEDOWN, 0);
        }
        for (int line = 0; line < 5; ++line) {
            SendMessageW(second.edit, WM_VSCROLL, SB_LINEDOWN, 0);
        }
        const LRESULT scroll_a = SendMessageW(first.edit, EM_GETFIRSTVISIBLELINE, 0, 0);
        const LRESULT scroll_b = SendMessageW(second.edit, EM_GETFIRSTVISIBLELINE, 0, 0);
        std::printf("direct_scroll_A,%lld\n", static_cast<long long>(scroll_a));
        std::printf("direct_scroll_B,%lld\n", static_cast<long long>(scroll_b));
        if (scroll_a != 2 || scroll_b != 5) {
            throw std::runtime_error("Independent cooperative scroll failed");
        }
    } catch (...) {
        if (first.frame) {
            DestroyWindow(first.frame);
        }
        if (second.frame) {
            DestroyWindow(second.frame);
        }
        throw;
    }
    if (first.frame) {
        DestroyWindow(first.frame);
    }
    if (second.frame) {
        DestroyWindow(second.frame);
    }
    return 0;
}

int main() {
    try {
        return run();
    } catch (const std::exception& exception) {
        std::fprintf(stderr, "win32-multiplex: %s\n", exception.what());
        return 1;
    }
}
