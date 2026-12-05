#include "capture.h"

#include <algorithm>
#include <vector>

using namespace Gdiplus;

namespace {
constexpr LONG MaxDimension = 8192;

class Surface {
public:
    Surface(HDC reference, LONG width, LONG height) : dc(CreateCompatibleDC(reference)) {
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        if (dc) bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap) previous = SelectObject(dc, bitmap);
        if (previous) pixels = static_cast<DWORD*>(bits);
    }

    ~Surface() {
        if (previous) SelectObject(dc, previous);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }

    HDC dc;
    DWORD* pixels = nullptr;

private:
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
};

void DrawPointer(HDC dc, const RECT& bounds) {
    CURSORINFO cursor = {};
    cursor.cbSize = sizeof(cursor);
    if (!GetCursorInfo(&cursor) || !(cursor.flags & CURSOR_SHOWING)) return;
    ICONINFO icon = {};
    if (!GetIconInfo(cursor.hCursor, &icon)) return;
    DrawIconEx(dc, cursor.ptScreenPos.x - bounds.left - static_cast<int>(icon.xHotspot),
               cursor.ptScreenPos.y - bounds.top - static_cast<int>(icon.yHotspot),
               cursor.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
    if (icon.hbmMask) DeleteObject(icon.hbmMask);
    if (icon.hbmColor) DeleteObject(icon.hbmColor);
}
}

Screenshot Capture(HWND target, const RECT& bounds, bool screenPixels, bool cursor) {
    const LONG width = bounds.right - bounds.left;
    const LONG height = bounds.bottom - bounds.top;
    if (width <= 0 || height <= 0 || width > MaxDimension || height > MaxDimension) return {};

    HDC screen = GetDC(nullptr);
    if (!screen) return {};
    Surface surface(screen, width, height);
    const size_t count = static_cast<size_t>(width) * height;
    constexpr DWORD untouched = 0x5a31de94;
    const bool isolated = target && !screenPixels;
    bool drawn = false;
    if (surface.pixels && isolated) {
        std::fill_n(surface.pixels, count, untouched);
        DWORD_PTR reply;
        // A successful PrintWindow return alone does not mean the target drew anything.
        if (SendMessageTimeoutW(target, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 300, &reply)) {
            PrintWindow(target, surface.dc, 0);
            GdiFlush();
            drawn = std::any_of(surface.pixels, surface.pixels + count,
                                [](DWORD pixel) { return pixel != untouched; });
            if (!drawn) {
                SendMessageTimeoutW(target, WM_PRINT, reinterpret_cast<WPARAM>(surface.dc),
                                    PRF_NONCLIENT | PRF_CLIENT | PRF_ERASEBKGND | PRF_CHILDREN,
                                    SMTO_ABORTIFHUNG, 500, &reply);
                GdiFlush();
                drawn = std::any_of(surface.pixels, surface.pixels + count,
                                    [](DWORD pixel) { return pixel != untouched; });
            }
        }
    } else if (surface.pixels) {
        drawn = BitBlt(surface.dc, 0, 0, width, height, screen, bounds.left, bounds.top,
                       SRCCOPY | CAPTUREBLT) != FALSE;
        GdiFlush();
    }
    ReleaseDC(nullptr, screen);
    if (!drawn) return {};

    // Record which pixels the window drew before GDI paints the cursor into the DIB.
    std::vector<BYTE> paintedMask;
    if (cursor && isolated) {
        paintedMask.resize(count);
        std::transform(surface.pixels, surface.pixels + count, paintedMask.begin(),
                       [](DWORD pixel) { return pixel != untouched; });
    }
    if (cursor) {
        DrawPointer(surface.dc, bounds);
        GdiFlush();
    }

    // Give GDI+ its own bitmap storage and explicitly write all four channels.
    Screenshot copy(new Bitmap(width, height, PixelFormat32bppARGB));
    BitmapData pixels = {};
    const Rect rectangle(0, 0, width, height);
    if (copy->GetLastStatus() != Ok ||
        copy->LockBits(&rectangle, ImageLockModeWrite, PixelFormat32bppARGB, &pixels) != Ok) return {};
    HRGN region = target ? CreateRectRgn(0, 0, 0, 0) : nullptr;
    const bool shaped = region && GetWindowRgn(target, region) != ERROR;
    bool hasVisiblePixels = false;
    for (LONG y = 0; y < height; ++y) {
        auto* row = reinterpret_cast<DWORD*>(static_cast<BYTE*>(pixels.Scan0) +
                                              static_cast<ptrdiff_t>(y) * pixels.Stride);
        for (LONG x = 0; x < width; ++x) {
            const size_t index = static_cast<size_t>(y) * width + x;
            const DWORD rgb = surface.pixels[index];
            const bool painted = !isolated || (cursor ? paintedMask[index] != 0 : rgb != untouched);
            const bool visible = painted && (!shaped || PtInRegion(region, x, y));
            row[x] = visible ? rgb | 0xff000000 : 0;
            hasVisiblePixels |= visible;
        }
    }
    if (region) DeleteObject(region);
    if (copy->UnlockBits(&pixels) != Ok || !hasVisiblePixels) return {};
    return copy;
}

Screenshot Compose(Bitmap& source, const Appearance& appearance) {
    const int padding = static_cast<int>(appearance.padding);
    const int width = source.GetWidth();
    const int height = source.GetHeight();
    const int shadowMargin = appearance.shadow ? 12 : 0;
    const int inset = padding + shadowMargin;
    const int canvasWidth = appearance.canvasWidth ? static_cast<int>(appearance.canvasWidth) : width + 2 * inset;
    const int canvasHeight = appearance.canvasHeight ? static_cast<int>(appearance.canvasHeight) : height + 2 * inset;
    if (canvasWidth < width + 2 * inset || canvasHeight < height + 2 * inset) return {};
    const int x = (canvasWidth - width) / 2;
    const int y = (canvasHeight - height) / 2;
    Screenshot output(new Bitmap(canvasWidth, canvasHeight, PixelFormat32bppARGB));
    if (output->GetLastStatus() != Ok) return {};
    Graphics graphics(output.get());
    const COLORREF color = appearance.background;
    graphics.Clear(appearance.transparent ? Color(0, 0, 0, 0)
                                          : Color(255, GetRValue(color), GetGValue(color), GetBValue(color)));
    if (appearance.shadow && !appearance.mask) {
        for (int radius = 8; radius >= 0; --radius) {
            SolidBrush brush(Color(12, 0, 0, 0));
            graphics.FillRectangle(&brush, x - radius, y + 4 - radius,
                                   width + radius * 2, height + radius * 2);
        }
    }
    if (appearance.mask) {
        ColorMatrix black = {{{0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0},
                              {0, 0, 0, 1, 0}, {0, 0, 0, 0, 1}}};
        ImageAttributes attributes;
        if (attributes.SetColorMatrix(&black) != Ok ||
            graphics.DrawImage(&source, Rect(x, y, width, height), 0, 0, width, height,
                               UnitPixel, &attributes) != Ok) return {};
    } else if (graphics.DrawImage(&source, Rect(x, y, width, height),
                                  0, 0, width, height, UnitPixel) != Ok) return {};
    return output;
}

bool SavePng(Bitmap& image, const wchar_t* path) {
    const CLSID pngEncoder = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    return image.Save(path, &pngEncoder, nullptr) == Ok;
}

bool CopyImage(HWND owner, Bitmap& image) {
    HBITMAP bitmap = nullptr;
    if (image.GetHBITMAP(Color(255, 255, 255, 255), &bitmap) != Ok) return false;

    const UINT width = image.GetWidth();
    const UINT height = image.GetHeight();
    HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + size_t(width) * height * 4);
    if (!data) {
        DeleteObject(bitmap);
        return false;
    }

    auto* header = static_cast<BITMAPINFOHEADER*>(GlobalLock(data));
    bool converted = false;
    if (header) {
        *header = {};
        header->biSize = sizeof(*header);
        header->biWidth = width;
        header->biHeight = height;
        header->biPlanes = 1;
        header->biBitCount = 32;
        header->biCompression = BI_RGB;
        HDC screen = GetDC(nullptr);
        if (screen) {
            converted = GetDIBits(screen, bitmap, 0, height, header + 1,
                                  reinterpret_cast<BITMAPINFO*>(header), DIB_RGB_COLORS) == static_cast<int>(height);
            ReleaseDC(nullptr, screen);
        }
        GlobalUnlock(data);
    }
    DeleteObject(bitmap);

    bool copied = false;
    if (converted && OpenClipboard(owner)) {
        copied = EmptyClipboard() && SetClipboardData(CF_DIB, data);
        CloseClipboard();
    }
    if (!copied) GlobalFree(data);
    return copied;
}
