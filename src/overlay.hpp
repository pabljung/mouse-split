#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>

namespace ms {

// Create, update, and destroy an overlay on the same window-owning thread.
class Overlay final {
public:
    Overlay(HINSTANCE instance, std::uint32_t rgb);
    ~Overlay();

    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void show(POINT position, const RECT& bounds);
    void hide() noexcept;

private:
    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

    HWND window_ = nullptr;
    COLORREF color_ = RGB(0, 0, 0);
    COLORREF transparent_ = RGB(1, 2, 3);
    RECT clip_{};
    bool clip_valid_ = false;
};

}  // namespace ms
