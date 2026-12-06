#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>
#include <string>
#include "preferences.hpp"

namespace ms {

// Create, update, and destroy an overlay on the same window-owning thread.
class Overlay final {
public:
    Overlay(HINSTANCE instance, std::uint32_t rgb);
    ~Overlay();

    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void set_identity(std::wstring name, bool show_name);
    void set_appearance(const CursorAppearance& appearance);
    // observed_cursor is a shape sampled at this exact position during native ownership.
    void show(POINT position, const RECT& bounds, bool native_owner = false,
              HCURSOR observed_cursor = nullptr, bool pressed = false);
    void hide() noexcept;

private:
    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    void render();
    void observe_cursor(HCURSOR cursor);

    HWND window_ = nullptr;
    COLORREF color_ = RGB(0, 0, 0);
    std::wstring name_;
    bool show_name_ = false;
    CursorAppearance appearance_;
    bool pressed_ = false;
    bool native_owner_ = false;
    bool image_dirty_ = true;
    int width_ = 32;
    int height_ = 40;
    POINT hotspot_{};
    POINT glyph_origin_{};
    HCURSOR source_cursor_ = nullptr; // Borrowed identity; never destroyed.
    HCURSOR cursor_copy_ = nullptr;
    bool label_left_ = false;
    bool label_above_ = false;
    bool label_below_ = false;
    POINT last_origin_{};
    bool visible_ = false;
    RECT clip_{};
    bool clip_valid_ = false;
};

}  // namespace ms
