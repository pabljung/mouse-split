#include "overlay.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ms {
namespace {

constexpr wchar_t kWindowClass[] = L"MouseSplitVirtualCursor";
constexpr int kFallbackSize = 24;
constexpr int kMaxCursorSize = 96;
constexpr int kNameSize = 14;
constexpr int kLabelHeight = 29;
constexpr int kNativeMarkerWidth = 14;
constexpr int kNativeMarkerHeight = 16;

int label_width(const std::wstring& name, bool enabled) {
    return enabled && !name.empty()
        ? std::min(230, std::max(56, static_cast<int>(name.size()) * 8 + 18)) : 0;
}

int clamp_coordinate(int value, int minimum, int maximum) noexcept {
    return std::max(minimum, std::min(value, maximum));
}

int clamp_extent(int value, int maximum) noexcept {
    return clamp_coordinate(value, 0, maximum);
}

[[noreturn]] void throw_last_error(const char* operation) {
    throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), operation);
}

struct Surface {
    explicit Surface(HDC screen, int width, int height)
        : dc(CreateCompatibleDC(screen)) {
        if (!dc) throw_last_error("CreateCompatibleDC");
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS,
                                  reinterpret_cast<void**>(&pixels), nullptr, 0);
        if (!bitmap) {
            DeleteDC(dc);
            throw_last_error("CreateDIBSection");
        }
        previous = SelectObject(dc, bitmap);
    }
    ~Surface() {
        SelectObject(dc, previous);
        DeleteObject(bitmap);
        DeleteDC(dc);
    }
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    std::uint32_t* pixels = nullptr;
};

void fill_surface(const Surface& surface, int width, int height, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    if (!brush) throw_last_error("CreateSolidBrush");
    RECT area{0, 0, width, height};
    FillRect(surface.dc, &area, brush);
    DeleteObject(brush);
}

void draw_fallback(HDC dc) {
    POINT arrow[]{{0, 0}, {0, 19}, {5, 15}, {9, 23}, {12, 21}, {8, 14}, {17, 14}};
    HBRUSH brush = CreateSolidBrush(RGB(255, 255, 255));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    Polygon(dc, arrow, static_cast<int>(sizeof(arrow) / sizeof(arrow[0])));
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void draw_marker(HDC dc, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(19, 23, 32));
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    Ellipse(dc, 1, 1, 13, 13);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void draw_name(HDC dc, const std::wstring& name, int x, int width, int height) {
    const RECT bubble{x, 1, width, std::min(height, 27)};
    HBRUSH background = CreateSolidBrush(RGB(25, 30, 41));
    HPEN border = CreatePen(PS_SOLID, 1, RGB(68, 76, 91));
    HGDIOBJ old_brush = SelectObject(dc, background);
    HGDIOBJ old_pen = SelectObject(dc, border);
    RoundRect(dc, bubble.left, bubble.top, bubble.right, bubble.bottom, 8, 8);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(border);
    DeleteObject(background);

    HFONT font = CreateFontW(-kNameSize, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (font) {
        HGDIOBJ old_font = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(243, 245, 249));
        RECT text{bubble.left + 8, bubble.top + 1, bubble.right - 7, bubble.bottom - 1};
        DrawTextW(dc, name.c_str(), static_cast<int>(name.size()), &text,
                  DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, old_font);
        DeleteObject(font);
    }
}

void cursor_geometry(HCURSOR cursor, int& width, int& height, POINT& hotspot) {
    width = kFallbackSize;
    height = kFallbackSize;
    hotspot = {0, 0};
    if (!cursor) return;
    ICONINFO info{};
    if (!GetIconInfo(cursor, &info)) return;
    BITMAP bitmap{};
    HBITMAP source = info.hbmColor ? info.hbmColor : info.hbmMask;
    if (source && GetObjectW(source, sizeof(bitmap), &bitmap) == sizeof(bitmap)) {
        const int original_width = (std::max)(1, static_cast<int>(bitmap.bmWidth));
        const int original_height = (std::max)(1, static_cast<int>(
            info.hbmColor ? bitmap.bmHeight : bitmap.bmHeight / 2));
        width = (std::min)(original_width, kMaxCursorSize);
        height = (std::min)(original_height, kMaxCursorSize);
        hotspot.x = clamp_coordinate(MulDiv(static_cast<int>(info.xHotspot), width, original_width), 0, width - 1);
        hotspot.y = clamp_coordinate(MulDiv(static_cast<int>(info.yHotspot), height, original_height), 0, height - 1);
    }
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
}

}  // namespace

Overlay::Overlay(HINSTANCE instance, std::uint32_t rgb)
    : color_(RGB((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff)) {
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
        kWindowClass, L"", WS_POPUP, 0, 0, 32, 40, nullptr, nullptr, instance, this);
    if (!window_) throw_last_error("CreateWindowExW");
}

Overlay::~Overlay() {
    if (window_) DestroyWindow(window_);
    if (cursor_copy_) DestroyIcon(cursor_copy_);
}

void Overlay::set_identity(std::wstring name, bool show_name) {
    if (name.size() > 40) name.resize(40);
    if (name_ == name && show_name_ == show_name) return;
    name_ = std::move(name);
    show_name_ = show_name;
    image_dirty_ = true;
}

void Overlay::observe_cursor(HCURSOR cursor) {
    if (!cursor) {
        if (!cursor_copy_ && !source_cursor_) return;
        if (cursor_copy_) DestroyIcon(cursor_copy_);
        cursor_copy_ = nullptr;
        source_cursor_ = nullptr;
        image_dirty_ = true;
        return;
    }
    if (cursor == source_cursor_) return;
    HCURSOR copy = static_cast<HCURSOR>(CopyIcon(cursor));
    if (!copy) {
        observe_cursor(nullptr);
        return;
    }
    if (cursor_copy_) DestroyIcon(cursor_copy_);
    cursor_copy_ = copy;
    source_cursor_ = cursor;
    image_dirty_ = true;
}

void Overlay::render() {
    int shape_width = kFallbackSize;
    int shape_height = kFallbackSize;
    POINT shape_hotspot{};
    if (cursor_copy_) cursor_geometry(cursor_copy_, shape_width, shape_height, shape_hotspot);
    const int glyph_width = native_owner_ ? kNativeMarkerWidth : shape_width;
    const int glyph_height = native_owner_ ? kNativeMarkerHeight : shape_height;
    const int name_width = label_width(name_, show_name_);
    glyph_origin_ = {name_width && label_left_ ? name_width + 5 : 0,
                     name_width && label_above_ ? kLabelHeight : 0};
    hotspot_ = {glyph_origin_.x + (native_owner_ ? 0 : shape_hotspot.x),
                glyph_origin_.y + (native_owner_ ? 0 : shape_hotspot.y)};
    width_ = glyph_width + (name_width ? name_width + 5 : 0);
    height_ = std::max(static_cast<int>(glyph_origin_.y) + glyph_height, name_width ? kLabelHeight : 0);

    HDC screen = GetDC(nullptr);
    if (!screen) throw_last_error("GetDC");
    try {
        Surface black(screen, width_, height_);
        Surface white(screen, width_, height_);
        Surface output(screen, width_, height_);
        fill_surface(black, width_, height_, RGB(0, 0, 0));
        fill_surface(white, width_, height_, RGB(255, 255, 255));

        SetViewportOrgEx(black.dc, glyph_origin_.x, glyph_origin_.y, nullptr);
        SetViewportOrgEx(white.dc, glyph_origin_.x, glyph_origin_.y, nullptr);
        if (native_owner_) {
            draw_marker(black.dc, color_);
            draw_marker(white.dc, color_);
        } else if (cursor_copy_) {
            DrawIconEx(black.dc, 0, 0, cursor_copy_, shape_width, shape_height, 0, nullptr, DI_NORMAL);
            DrawIconEx(white.dc, 0, 0, cursor_copy_, shape_width, shape_height, 0, nullptr, DI_NORMAL);
        } else {
            draw_fallback(black.dc);
            draw_fallback(white.dc);
        }
        SetViewportOrgEx(black.dc, 0, 0, nullptr);
        SetViewportOrgEx(white.dc, 0, 0, nullptr);
        if (name_width) {
            const int x = label_left_ ? 0 : glyph_width + 5;
            draw_name(black.dc, name_, x, x + name_width, kLabelHeight);
            draw_name(white.dc, name_, x, x + name_width, kLabelHeight);
        }

        const int count = width_ * height_;
        for (int i = 0; i < count; ++i) {
            const std::uint32_t dark = black.pixels[i];
            const std::uint32_t light = white.pixels[i];
            const int db = std::abs(static_cast<int>(light & 0xff) - static_cast<int>(dark & 0xff));
            const int dg = std::abs(static_cast<int>((light >> 8) & 0xff) -
                                    static_cast<int>((dark >> 8) & 0xff));
            const int dr = std::abs(static_cast<int>((light >> 16) & 0xff) -
                                    static_cast<int>((dark >> 16) & 0xff));
            const bool inverse = cursor_copy_ && (dark & 0x00ffffff) > (light & 0x00ffffff);
            const int x = i % width_ - glyph_origin_.x;
            const int y = i / width_ - glyph_origin_.y;
            const bool shape = !native_owner_ && x >= 0 && y >= 0 && x < shape_width && y < shape_height;
            const int alpha = shape && inverse ? 255 : 255 - std::max({db, dg, dr});
            if (shape) {
                const int brightness = static_cast<int>(((dark >> 16) & 0xff) +
                                                        ((dark >> 8) & 0xff) + (dark & 0xff)) / 3;
                const int factor = 95 + brightness * 160 / 255;
                const int r = GetRValue(color_) * factor * alpha / (255 * 255);
                const int g = GetGValue(color_) * factor * alpha / (255 * 255);
                const int b = GetBValue(color_) * factor * alpha / (255 * 255);
                output.pixels[i] = (static_cast<std::uint32_t>(alpha) << 24) |
                                   (static_cast<std::uint32_t>(r) << 16) |
                                   (static_cast<std::uint32_t>(g) << 8) |
                                   static_cast<std::uint32_t>(b);
            } else {
                output.pixels[i] = (static_cast<std::uint32_t>(alpha) << 24) |
                                   (dark & 0x00ffffff);
            }
        }

        RECT current{};
        GetWindowRect(window_, &current);
        POINT destination{current.left, current.top};
        POINT source{};
        SIZE size{width_, height_};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        if (!UpdateLayeredWindow(window_, screen, &destination, &size, output.dc,
                                 &source, 0, &blend, ULW_ALPHA)) {
            throw_last_error("UpdateLayeredWindow");
        }
        image_dirty_ = false;
        clip_valid_ = false;
    } catch (...) {
        ReleaseDC(nullptr, screen);
        throw;
    }
    ReleaseDC(nullptr, screen);
}

void Overlay::show(POINT position, const RECT& bounds, bool native_owner,
                   HCURSOR observed_cursor) {
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom) {
        throw std::invalid_argument("Overlay monitor bounds must have positive area");
    }
    if (native_owner_ != native_owner) {
        native_owner_ = native_owner;
        image_dirty_ = true;
    }
    observe_cursor(native_owner ? nullptr : observed_cursor);
    const int name_width = label_width(name_, show_name_);
    const int shape_space = native_owner ? kNativeMarkerWidth : (cursor_copy_ ? kMaxCursorSize : kFallbackSize);
    const bool left = name_width && bounds.right - position.x < name_width + shape_space + 24 &&
                      position.x - bounds.left >= name_width + 24;
    const bool above = name_width && bounds.bottom - position.y < kLabelHeight + 18 &&
                       position.y - bounds.top >= kLabelHeight + 24;
    if (left != label_left_ || above != label_above_) {
        label_left_ = left;
        label_above_ = above;
        image_dirty_ = true;
    }
    if (image_dirty_) render();

    const int hotspot_x = clamp_coordinate(position.x, bounds.left, bounds.right - 1);
    const int hotspot_y = clamp_coordinate(position.y, bounds.top, bounds.bottom - 1);
    const int x = hotspot_x + (native_owner_ ?
        (hotspot_x + kNativeMarkerWidth + 18 <= bounds.right ? 18 : -kNativeMarkerWidth - 8)
        - glyph_origin_.x : -hotspot_.x);
    const int y = hotspot_y + (native_owner_ ?
        (hotspot_y + kNativeMarkerHeight + 18 <= bounds.bottom ? 18 : -kNativeMarkerHeight - 8)
        - glyph_origin_.y : -hotspot_.y);
    const RECT clip{clamp_extent(bounds.left - x, width_),
                    clamp_extent(bounds.top - y, height_),
                    clamp_extent(bounds.right - x, width_),
                    clamp_extent(bounds.bottom - y, height_)};
    if (!clip_valid_ || !EqualRect(&clip_, &clip)) {
        HRGN region = CreateRectRgn(clip.left, clip.top, clip.right, clip.bottom);
        if (!region) throw_last_error("CreateRectRgn");
        if (SetWindowRgn(window_, region, FALSE) == 0) {
            const DWORD error = GetLastError();
            DeleteObject(region);
            throw std::system_error(static_cast<int>(error), std::system_category(), "SetWindowRgn");
        }
        clip_ = clip;
        clip_valid_ = true;
    }
    if (!visible_ || x != last_origin_.x || y != last_origin_.y) {
        const UINT flags = SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOREDRAW | SWP_NOSIZE |
                           (visible_ ? SWP_NOZORDER : 0);
        if (!SetWindowPos(window_, HWND_TOPMOST, x, y, width_, height_, flags)) {
            throw_last_error("SetWindowPos");
        }
        last_origin_ = {x, y};
        visible_ = true;
    }
}

void Overlay::hide() noexcept {
    if (window_) ShowWindow(window_, SW_HIDE);
    visible_ = false;
}

LRESULT CALLBACK Overlay::window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace ms
