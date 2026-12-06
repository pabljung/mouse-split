#pragma once

#include <windows.h>

namespace ms::ui {

struct Palette {
    COLORREF background;
    COLORREF rail;
    COLORREF panel;
    COLORREF field;
    COLORREF border;
    COLORREF text;
    COLORREF muted;
    COLORREF accent;
    COLORREF accent_text;
    COLORREF selected;
    COLORREF hover;
    COLORREF success;
    COLORREF dot;
};

inline Palette colors(bool dark) noexcept {
    HIGHCONTRASTW contrast{sizeof(contrast)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
        (contrast.dwFlags & HCF_HIGHCONTRASTON)) {
        const auto window = GetSysColor(COLOR_WINDOW);
        const auto text = GetSysColor(COLOR_WINDOWTEXT);
        const auto button = GetSysColor(COLOR_BTNFACE);
        const auto selection = GetSysColor(COLOR_HIGHLIGHT);
        return {window, button, window, window, text, text, text, selection,
                GetSysColor(COLOR_HIGHLIGHTTEXT), selection, button, text, text};
    }
    if (dark) {
        return {
            RGB(16, 20, 29), RGB(20, 25, 36), RGB(25, 32, 46), RGB(30, 39, 56),
            RGB(52, 64, 86), RGB(235, 241, 250), RGB(158, 172, 196),
            RGB(160, 180, 255), RGB(17, 24, 47), RGB(43, 55, 86),
            RGB(38, 48, 70), RGB(109, 222, 169), RGB(54, 67, 92),
        };
    }
    return {
        RGB(244, 246, 251), RGB(235, 239, 247), RGB(255, 255, 255), RGB(247, 249, 253),
        RGB(211, 219, 233), RGB(25, 35, 57), RGB(75, 92, 122),
        RGB(64, 83, 183), RGB(255, 255, 255), RGB(225, 233, 254),
        RGB(235, 240, 252), RGB(19, 117, 77), RGB(202, 213, 232),
    };
}

inline void fill(HDC dc, const RECT& area, COLORREF color) noexcept {
    HBRUSH brush = CreateSolidBrush(color);
    if (brush) {
        FillRect(dc, &area, brush);
        DeleteObject(brush);
    }
}

inline void rounded(HDC dc, RECT area, int radius, COLORREF fill_color,
                    COLORREF stroke) noexcept {
    const HBRUSH brush = CreateSolidBrush(fill_color);
    const HPEN pen = CreatePen(PS_SOLID, 1, stroke);
    if (brush && pen) {
        const auto old_brush = SelectObject(dc, brush);
        const auto old_pen = SelectObject(dc, pen);
        RoundRect(dc, area.left, area.top, area.right, area.bottom, radius, radius);
        SelectObject(dc, old_pen);
        SelectObject(dc, old_brush);
    }
    if (pen) DeleteObject(pen);
    if (brush) DeleteObject(brush);
}

inline void label(HDC dc, RECT area, const wchar_t* value, HFONT font, COLORREF color,
                  UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS) noexcept {
    const auto old_font = font ? SelectObject(dc, font) : nullptr;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, value, -1, &area, flags | DT_NOPREFIX);
    if (old_font) SelectObject(dc, old_font);
}

}  // namespace ms::ui
