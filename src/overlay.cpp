#include "overlay.hpp"

#include <stdexcept>
#include <system_error>

namespace ms {
namespace {

constexpr wchar_t kWindowClass[] = L"MouseSplitVirtualCursor";
constexpr int kCursorSize = 24;

int clamp_coordinate(int coordinate, int minimum, int maximum) noexcept {
    if (coordinate < minimum) {
        return minimum;
    }
    return coordinate > maximum ? maximum : coordinate;
}

int clamp_extent(int coordinate, int limit) noexcept {
    if (coordinate < 0) {
        return 0;
    }
    return coordinate > limit ? limit : coordinate;
}

[[noreturn]] void throw_last_error(const char* operation) {
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), operation);
}

}  // namespace

Overlay::Overlay(HINSTANCE instance, std::uint32_t rgb)
    : color_(RGB((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff)) {
    if (color_ == transparent_) {
        transparent_ = RGB(1, 3, 2);
    }

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = kWindowClass;
    if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        throw_last_error("RegisterClassExW");
    }

    window_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kWindowClass, L"", WS_POPUP, 0, 0, kCursorSize, kCursorSize,
        nullptr, nullptr, instance, this);
    if (window_ == nullptr) {
        throw_last_error("CreateWindowExW");
    }
    if (!SetLayeredWindowAttributes(window_, transparent_, 0, LWA_COLORKEY)) {
        const DWORD error = GetLastError();
        DestroyWindow(window_);
        window_ = nullptr;
        throw std::system_error(static_cast<int>(error), std::system_category(), "SetLayeredWindowAttributes");
    }
}

Overlay::~Overlay() {
    if (window_ != nullptr) {
        DestroyWindow(window_);
    }
}

void Overlay::show(POINT position, const RECT& bounds) {
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom) {
        throw std::invalid_argument("Overlay monitor bounds must have positive area");
    }

    const int x = clamp_coordinate(position.x, bounds.left, bounds.right - 1);
    const int y = clamp_coordinate(position.y, bounds.top, bounds.bottom - 1);
    const RECT clip{
        clamp_extent(bounds.left - x, kCursorSize),
        clamp_extent(bounds.top - y, kCursorSize),
        clamp_extent(bounds.right - x, kCursorSize),
        clamp_extent(bounds.bottom - y, kCursorSize),
    };

    if (!clip_valid_ || !EqualRect(&clip_, &clip)) {
        HRGN region = CreateRectRgn(clip.left, clip.top, clip.right, clip.bottom);
        if (region == nullptr) {
            throw_last_error("CreateRectRgn");
        }
        if (SetWindowRgn(window_, region, TRUE) == 0) {
            const DWORD error = GetLastError();
            DeleteObject(region);
            throw std::system_error(static_cast<int>(error), std::system_category(), "SetWindowRgn");
        }
        clip_ = clip;
        clip_valid_ = true;
    }

    if (!SetWindowPos(window_, HWND_TOPMOST, x, y, kCursorSize, kCursorSize,
                      SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
        throw_last_error("SetWindowPos");
    }
}

void Overlay::hide() noexcept {
    if (window_ != nullptr) {
        ShowWindow(window_, SW_HIDE);
    }
}

LRESULT CALLBACK Overlay::window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }

    if (message == WM_ERASEBKGND) {
        return 1;
    }

    if (message == WM_PAINT) {
        const auto* overlay = reinterpret_cast<const Overlay*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        if (dc != nullptr && overlay != nullptr) {
            HBRUSH background = CreateSolidBrush(overlay->transparent_);
            if (background != nullptr) {
                RECT area{0, 0, kCursorSize, kCursorSize};
                FillRect(dc, &area, background);
                DeleteObject(background);
            }

            HBRUSH fill = CreateSolidBrush(overlay->color_);
            HPEN outline = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
            if (fill != nullptr && outline != nullptr) {
                HGDIOBJ old_brush = SelectObject(dc, fill);
                HGDIOBJ old_pen = SelectObject(dc, outline);
                POINT arrow[]{{0, 0}, {0, 18}, {5, 14}, {9, 22}, {12, 20}, {8, 13}, {16, 13}};
                Polygon(dc, arrow, static_cast<int>(sizeof(arrow) / sizeof(arrow[0])));
                SelectObject(dc, old_pen);
                SelectObject(dc, old_brush);
            }
            SetPixel(dc, 0, 0, RGB(0, 0, 0));
            if (fill != nullptr) {
                DeleteObject(fill);
            }
            if (outline != nullptr) {
                DeleteObject(outline);
            }
        }
        EndPaint(window, &paint);
        return 0;
    }

    return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace ms
