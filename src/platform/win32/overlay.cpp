#include "overlay.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

namespace ms {
namespace {

constexpr wchar_t kWindowClass[] = L"MouseSplitVirtualCursor";
constexpr int kFallbackSize = 24;
constexpr int kMaxCursorSize = 96;
constexpr int kNativeMarkerWidth = 14;
constexpr int kNativeMarkerHeight = 16;

int label_width(const std::wstring& name, bool enabled, int font_size) {
    return enabled && !name.empty()
        ? std::min(320, std::max(56, static_cast<int>(name.size()) * (font_size * 3 / 5) + 18)) : 0;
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

void draw_fallback(HDC dc, int style) {
    if (style == 1) {
        HBRUSH brush = CreateSolidBrush(RGB(255, 255, 255));
        HGDIOBJ old = SelectObject(dc, brush);
        Ellipse(dc, 0, 0, 13, 13);
        SelectObject(dc, old);
        DeleteObject(brush);
        return;
    }
    if (style == 2) {
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
        HGDIOBJ old = SelectObject(dc, pen);
        MoveToEx(dc, 10, 0, nullptr); LineTo(dc, 10, 21);
        MoveToEx(dc, 0, 10, nullptr); LineTo(dc, 21, 10);
        SelectObject(dc, old);
        DeleteObject(pen);
        return;
    }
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

void draw_marker(HDC dc, COLORREF color, int style) {
    HBRUSH brush = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(19, 23, 32));
    HGDIOBJ old_brush = SelectObject(dc, brush);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    if (style == 2) {
        MoveToEx(dc, 7, 0, nullptr); LineTo(dc, 7, 14);
        MoveToEx(dc, 0, 7, nullptr); LineTo(dc, 14, 7);
    } else {
        Ellipse(dc, 1, 1, style == 1 ? 10 : 13, style == 1 ? 10 : 13);
    }
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void draw_name(HDC dc, const std::wstring& name, int x, int y, int width, int height, int font_size) {
    const RECT bubble{x, y, width, height};
    HBRUSH background = CreateSolidBrush(RGB(25, 30, 41));
    HPEN border = CreatePen(PS_SOLID, 1, RGB(68, 76, 91));
    HGDIOBJ old_brush = SelectObject(dc, background);
    HGDIOBJ old_pen = SelectObject(dc, border);
    RoundRect(dc, bubble.left, bubble.top, bubble.right, bubble.bottom, 8, 8);
    SelectObject(dc, old_pen);
    SelectObject(dc, old_brush);
    DeleteObject(border);
    DeleteObject(background);

    HFONT font = CreateFontW(-font_size, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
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

void Overlay::set_appearance(const CursorAppearance& appearance) {
    if (appearance_.scale_percent == appearance.scale_percent &&
        appearance_.opacity_percent == appearance.opacity_percent &&
        appearance_.outline_width == appearance.outline_width &&
        appearance_.outline_color == appearance.outline_color &&
        appearance_.style == appearance.style &&
        appearance_.name_size == appearance.name_size &&
        appearance_.name_opacity_percent == appearance.name_opacity_percent &&
        appearance_.name_position == appearance.name_position &&
        appearance_.shadow == appearance.shadow &&
        appearance_.click_highlight == appearance.click_highlight) return;
    appearance_ = appearance;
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
    const int glyph_width = MulDiv(native_owner_ ? kNativeMarkerWidth : shape_width,
                                   appearance_.scale_percent, 100);
    const int glyph_height = MulDiv(native_owner_ ? kNativeMarkerHeight : shape_height,
                                    appearance_.scale_percent, 100);
    const int name_width = label_width(name_, show_name_, appearance_.name_size);
    const int label_height = appearance_.name_size + 15;
    const int margin = std::max(appearance_.outline_width,
                                appearance_.click_highlight ? 3 : 0) +
                       (appearance_.shadow ? 2 : 0);
    glyph_origin_ = {margin + (name_width && label_left_ ? name_width + 5 : 0),
                     margin + (name_width && label_above_ ? label_height + 5 : 0)};
    hotspot_ = {glyph_origin_.x + (native_owner_ ? 0 : shape_hotspot.x),
                glyph_origin_.y + (native_owner_ ? 0 : shape_hotspot.y)};
    if (!native_owner_) {
        hotspot_.x = glyph_origin_.x + MulDiv(shape_hotspot.x, appearance_.scale_percent, 100);
        hotspot_.y = glyph_origin_.y + MulDiv(shape_hotspot.y, appearance_.scale_percent, 100);
    }
    width_ = glyph_width + margin * 2 + (name_width && !label_above_ && !label_below_ ? name_width + 5 : 0);
    width_ = std::max(width_, name_width + margin * 2);
    height_ = glyph_height + margin * 2 + (name_width && (label_above_ || label_below_) ? label_height + 5 : 0);
    height_ = std::max(height_, name_width ? label_height + margin * 2 : 0);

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
            for (HDC dc : {black.dc, white.dc}) {
                SetMapMode(dc, MM_ANISOTROPIC);
                SetWindowExtEx(dc, kNativeMarkerWidth, kNativeMarkerHeight, nullptr);
                SetViewportExtEx(dc, glyph_width, glyph_height, nullptr);
                draw_marker(dc, color_, appearance_.style);
                SetMapMode(dc, MM_TEXT);
            }
        } else if (cursor_copy_) {
            DrawIconEx(black.dc, 0, 0, cursor_copy_, glyph_width, glyph_height, 0, nullptr, DI_NORMAL);
            DrawIconEx(white.dc, 0, 0, cursor_copy_, glyph_width, glyph_height, 0, nullptr, DI_NORMAL);
        } else {
            for (HDC dc : {black.dc, white.dc}) {
                SetMapMode(dc, MM_ANISOTROPIC);
                SetWindowExtEx(dc, kFallbackSize, kFallbackSize, nullptr);
                SetViewportExtEx(dc, glyph_width, glyph_height, nullptr);
                draw_fallback(dc, appearance_.style);
                SetMapMode(dc, MM_TEXT);
            }
        }
        SetViewportOrgEx(black.dc, 0, 0, nullptr);
        SetViewportOrgEx(white.dc, 0, 0, nullptr);
        if (name_width) {
            const int x = label_left_ ? margin : (label_above_ || label_below_ ? margin : glyph_origin_.x + glyph_width + 5);
            const int y = label_above_ ? margin : (label_below_ ? glyph_origin_.y + glyph_height + 5 : margin);
            draw_name(black.dc, name_, x, y, x + name_width, y + label_height, appearance_.name_size);
            draw_name(white.dc, name_, x, y, x + name_width, y + label_height, appearance_.name_size);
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
            const bool shape = x >= 0 && y >= 0 && x < glyph_width && y < glyph_height;
            const int alpha = shape && inverse ? 255 : 255 - std::max({db, dg, dr});
            if (shape && !native_owner_) {
                const int brightness = static_cast<int>(((dark >> 16) & 0xff) +
                                                        ((dark >> 8) & 0xff) + (dark & 0xff)) / 3;
                const int factor = 95 + brightness * 160 / 255;
                const int r = GetRValue(color_) * factor * alpha / (255 * 255);
                const int g = GetGValue(color_) * factor * alpha / (255 * 255);
                const int b = GetBValue(color_) * factor * alpha / (255 * 255);
                const int scaled = alpha * appearance_.opacity_percent / 100;
                output.pixels[i] = (static_cast<std::uint32_t>(scaled) << 24) |
                                   (static_cast<std::uint32_t>(r * appearance_.opacity_percent / 100) << 16) |
                                   (static_cast<std::uint32_t>(g * appearance_.opacity_percent / 100) << 8) |
                                   static_cast<std::uint32_t>(b * appearance_.opacity_percent / 100);
            } else {
                const int opacity = shape ? appearance_.opacity_percent : appearance_.name_opacity_percent;
                const int scaled = alpha * opacity / 100;
                output.pixels[i] = (static_cast<std::uint32_t>(scaled) << 24) |
                                   (static_cast<std::uint32_t>(((dark >> 16) & 0xff) * scaled / 255) << 16) |
                                   (static_cast<std::uint32_t>(((dark >> 8) & 0xff) * scaled / 255) << 8) |
                                   static_cast<std::uint32_t>((dark & 0xff) * scaled / 255);
            }
        }

        // Expand the glyph silhouette into the reserved margin; do not touch the name.
        if (appearance_.outline_width || appearance_.shadow ||
            (appearance_.click_highlight && pressed_)) {
            const int radius = std::max(appearance_.outline_width,
                                        appearance_.click_highlight && pressed_ ? 3 : 0);
            std::vector<std::uint32_t> original(output.pixels, output.pixels + count);
            const auto rgb = appearance_.click_highlight && pressed_ ?
                static_cast<std::uint32_t>(color_) :
                static_cast<std::uint32_t>(RGB((appearance_.outline_color >> 16) & 0xff,
                    (appearance_.outline_color >> 8) & 0xff, appearance_.outline_color & 0xff));
            for (int dy = -radius; dy < glyph_height + radius + (appearance_.shadow ? 2 : 0); ++dy) {
                for (int dx = -radius; dx < glyph_width + radius + (appearance_.shadow ? 2 : 0); ++dx) {
                    const int px = glyph_origin_.x + dx, py = glyph_origin_.y + dy;
                    if (px < 0 || py < 0 || px >= width_ || py >= height_) continue;
                    const int target = py * width_ + px;
                    if (original[target] >> 24) continue;
                    bool edge = false;
                    for (int oy = -radius; oy <= radius && !edge; ++oy) {
                        for (int ox = -radius; ox <= radius; ++ox) {
                            const int sx = dx + ox, sy = dy + oy;
                            if (sx >= 0 && sy >= 0 && sx < glyph_width && sy < glyph_height &&
                                (original[(glyph_origin_.y + sy) * width_ + glyph_origin_.x + sx] >> 24)) {
                                edge = true; break;
                            }
                        }
                    }
                    const int shadow_x = dx - 2, shadow_y = dy - 2;
                    const bool shadow_pixel = appearance_.shadow && shadow_x >= 0 && shadow_y >= 0 &&
                        shadow_x < glyph_width && shadow_y < glyph_height &&
                        (original[(glyph_origin_.y + shadow_y) * width_ + glyph_origin_.x + shadow_x] >> 24);
                    if (edge || shadow_pixel) {
                        const int alpha = edge ? 180 : 70;
                        const auto color = edge ? rgb : static_cast<std::uint32_t>(RGB(0, 0, 0));
                        output.pixels[target] = (static_cast<std::uint32_t>(alpha) << 24) |
                            ((color & 0xff) * alpha / 255 << 16) |
                            (((color >> 8) & 0xff) * alpha / 255 << 8) |
                            (((color >> 16) & 0xff) * alpha / 255);
                    }
                }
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
                   HCURSOR observed_cursor, bool pressed) {
    if (bounds.left >= bounds.right || bounds.top >= bounds.bottom) {
        throw std::invalid_argument("Overlay monitor bounds must have positive area");
    }
    if (native_owner_ != native_owner) {
        native_owner_ = native_owner;
        image_dirty_ = true;
    }
    observe_cursor(native_owner ? nullptr : observed_cursor);
    const bool highlight = appearance_.click_highlight && pressed;
    if (pressed_ != highlight) { pressed_ = highlight; image_dirty_ = true; }
    const int name_width = label_width(name_, show_name_, appearance_.name_size);
    const int shape_space = MulDiv(native_owner ? kNativeMarkerWidth :
        (cursor_copy_ ? kMaxCursorSize : kFallbackSize), appearance_.scale_percent, 100);
    const int label_height = appearance_.name_size + 15;
    const bool left = appearance_.name_position == 2 ||
                      (appearance_.name_position == 0 && name_width &&
                       bounds.right - position.x < name_width + shape_space + 24 &&
                      position.x - bounds.left >= name_width + 24);
    const bool above = appearance_.name_position == 3 ||
                       (appearance_.name_position == 0 && name_width &&
                        bounds.bottom - position.y < label_height + 18 &&
                        position.y - bounds.top >= label_height + 24);
    const bool below = appearance_.name_position == 4;
    if (left != label_left_ || above != label_above_ || below != label_below_) {
        label_left_ = left;
        label_above_ = above;
        label_below_ = below;
        image_dirty_ = true;
    }
    if (image_dirty_) render();

    const int hotspot_x = clamp_coordinate(position.x, bounds.left, bounds.right - 1);
    const int hotspot_y = clamp_coordinate(position.y, bounds.top, bounds.bottom - 1);
    const int x = hotspot_x + (native_owner_ ?
        (hotspot_x + shape_space + 18 <= bounds.right ? 18 : -shape_space - 8)
        - glyph_origin_.x : -hotspot_.x);
    const int y = hotspot_y + (native_owner_ ?
        (hotspot_y + MulDiv(kNativeMarkerHeight, appearance_.scale_percent, 100) + 18 <= bounds.bottom ?
         18 : -MulDiv(kNativeMarkerHeight, appearance_.scale_percent, 100) - 8)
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
