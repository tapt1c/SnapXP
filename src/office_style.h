#pragma once

#include <wxx_wincore.h>

inline COLORREF Blend(COLORREF base, COLORREF tint, int percent) {
    const auto mix = [percent](BYTE a, BYTE b) {
        return static_cast<BYTE>((a * (100 - percent) + b * percent) / 100);
    };
    return RGB(mix(GetRValue(base), GetRValue(tint)), mix(GetGValue(base), GetGValue(tint)),
               mix(GetBValue(base), GetBValue(tint)));
}

inline bool HighContrastEnabled() {
    HIGHCONTRASTW contrast = {};
    contrast.cbSize = sizeof(contrast);
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

inline void DrawOfficeBand(const Win32xx::CDC& surface, const RECT& bounds, COLORREF accent) {
    const COLORREF face = GetSysColor(COLOR_BTNFACE);
    surface.GradientFill(Blend(face, GetSysColor(COLOR_WINDOW), 75),
                         Blend(face, accent, 30), bounds, TRUE);
}
