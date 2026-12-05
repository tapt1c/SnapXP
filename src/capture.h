#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <memory>

struct Appearance {
    UINT padding;
    bool shadow;
    bool transparent;
    COLORREF background;
    UINT canvasWidth;
    UINT canvasHeight;
    bool mask;
};

using Screenshot = std::unique_ptr<Gdiplus::Bitmap>;

Screenshot Capture(HWND target, const RECT& bounds, bool screenPixels, bool cursor);
Screenshot Compose(Gdiplus::Bitmap& source, const Appearance& appearance);
bool SavePng(Gdiplus::Bitmap& image, const wchar_t* path);
bool CopyImage(HWND owner, Gdiplus::Bitmap& image);
