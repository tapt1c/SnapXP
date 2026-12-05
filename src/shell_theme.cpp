#include "shell_theme.h"

#include <uxtheme.h>
#include <cwchar>
#include <cwctype>
#include <string>

namespace {
std::wstring ReadUiFile(HMODULE library) {
    const HRSRC resource = FindResourceW(library, MAKEINTRESOURCEW(1), L"UIFILE");
    if (!resource) return {};
    const DWORD size = SizeofResource(library, resource);
    const HGLOBAL loaded = LoadResource(library, resource);
    const auto* bytes = loaded ? static_cast<const BYTE*>(LockResource(loaded)) : nullptr;
    if (!bytes || size < 2 || size > 1024 * 1024) return {};

    const bool bom = bytes[0] == 0xff && bytes[1] == 0xfe;
    const bool wide = bom || (bytes[0] == '<' && bytes[1] == 0);
    std::wstring result;
    result.reserve(size);
    for (DWORD i = bom ? 2 : 0; i + (wide ? 1 : 0) < size; i += wide ? 2 : 1) {
        const wchar_t value = wide ? static_cast<wchar_t>(bytes[i] | (bytes[i + 1] << 8)) : bytes[i];
        if (value && !iswspace(value) && value != L'\'' && value != L'"') {
            result.push_back(static_cast<wchar_t>(towlower(value)));
        }
    }
    return result;
}

std::wstring Section(const std::wstring& text, const wchar_t* name) {
    size_t cursor = 0;
    while ((cursor = text.find(L"<style", cursor)) != std::wstring::npos) {
        const size_t open = text.find(L'>', cursor);
        if (open == std::wstring::npos) break;
        const size_t close = text.find(L"</style>", open + 1);
        if (close == std::wstring::npos) break;
        const auto attributes = text.substr(cursor + 6, open - cursor - 6);
        if (attributes.find(std::wstring(L"resid=") + name) != std::wstring::npos) {
            return text.substr(open + 1, close - open - 1);
        }
        cursor = close + 8;
    }
    return {};
}

std::wstring Rule(const std::wstring& section, const wchar_t* selector, bool exact) {
    size_t cursor = 0;
    while (cursor < section.size()) {
        const size_t open = section.find(L'{', cursor);
        if (open == std::wstring::npos) break;
        const size_t close = section.find(L'}', open + 1);
        if (close == std::wstring::npos) break;
        const auto name = section.substr(cursor, open - cursor);
        const bool matches = exact ? name == selector : name.find(selector) != std::wstring::npos;
        if (matches && name.find(L"focused") == std::wstring::npos) {
            return section.substr(open + 1, close - open - 1);
        }
        cursor = close + 1;
    }
    return {};
}

std::wstring Property(const std::wstring& rule, const wchar_t* property) {
    const auto start = rule.find(property);
    if (start == std::wstring::npos) return {};
    const size_t value = start + lstrlenW(property);
    return rule.substr(value, rule.find(L';', value) - value);
}

COLORREF RgbValue(const std::wstring& value) {
    if (value.compare(0, 4, L"rgb(") != 0) return CLR_INVALID;
    const wchar_t* next = value.c_str() + 4;
    DWORD rgb[3] = {};
    for (int i = 0; i < 3; ++i) {
        wchar_t* end;
        rgb[i] = wcstoul(next, &end, 10);
        if (end == next || rgb[i] > 255 || *end != (i == 2 ? L')' : L',')) return CLR_INVALID;
        next = end + 1;
    }
    return RGB(rgb[0], rgb[1], rgb[2]);
}

HBITMAP ThemeBitmap(HMODULE library, const std::wstring& value) {
    if (value.compare(0, 6, L"rcbmp(") != 0) return nullptr;
    const wchar_t* id = value.c_str() + 6;
    wchar_t* end;
    const auto resource = wcstoul(id, &end, 10);
    if (end == id || *end != L',' || !resource || resource > 65535) return nullptr;
    return static_cast<HBITMAP>(LoadImageW(library, MAKEINTRESOURCEW(resource), IMAGE_BITMAP,
                                          0, 0, LR_CREATEDIBSECTION));
}

bool DrawPart(HDC dc, const RECT& rect, HBITMAP image, COLORREF color, bool keyed) {
    bool painted = false;
    if (color != CLR_INVALID) {
        const HBRUSH brush = CreateSolidBrush(color);
        if (brush) {
            painted = FillRect(dc, &rect, brush) != 0;
            DeleteObject(brush);
        }
    }
    BITMAP dimensions = {};
    if (!image || !GetObjectW(image, sizeof(dimensions), &dimensions)) return painted;
    const HDC memory = CreateCompatibleDC(dc);
    if (!memory) return painted;
    const HGDIOBJ original = SelectObject(memory, image);
    if (original) {
        const int width = rect.right - rect.left, height = rect.bottom - rect.top;
        const bool drawn = keyed ?
            TransparentBlt(dc, rect.left, rect.top, width, height, memory, 0, 0,
                           dimensions.bmWidth, dimensions.bmHeight, RGB(255, 0, 255)) != FALSE :
            StretchBlt(dc, rect.left, rect.top, width, height, memory, 0, 0,
                       dimensions.bmWidth, dimensions.bmHeight, SRCCOPY) != FALSE;
        painted |= drawn;
        SelectObject(memory, original);
    }
    DeleteDC(memory);
    return painted;
}
}

ShellTheme::~ShellTheme() {
    Clear();
}

void ShellTheme::Clear() {
    if (sidebar) DeleteObject(sidebar);
    if (heading) DeleteObject(heading);
    sidebar = nullptr;
    heading = nullptr;
    body = CLR_INVALID;
    headingText = CLR_INVALID;
    sidebarColor = CLR_INVALID;
    headingColor = CLR_INVALID;
}

void ShellTheme::Load() {
    Clear();
    wchar_t style[MAX_PATH], scheme[64];
    if (FAILED(GetCurrentThemeName(style, ARRAYSIZE(style), scheme, ARRAYSIZE(scheme), nullptr, 0))) return;
    if (!scheme[0] || wcspbrk(scheme, L"\\\\/:") || wcsstr(scheme, L"..")) return;
    wchar_t* slash = wcsrchr(style, L'\\');
    if (!slash) return;
    const std::wstring path = std::wstring(style, slash + 1) + L"Shell\\" + scheme + L"\\shellstyle.dll";
    if (path.size() >= MAX_PATH) return;
    const HMODULE library = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
    if (!library) return;

    const auto ui = ReadUiFile(library);
    const auto groups = Section(ui, L"sectionss");
    const auto title = Rule(groups, L"button", true);
    const auto panel = Rule(Section(ui, L"taskpane"), L"atom(sectionlist)", false);
    const auto headingBackground = Property(title, L"background:");
    const auto panelBackground = Property(panel, L"background:");
    sidebar = ThemeBitmap(library, panelBackground);
    heading = ThemeBitmap(library, headingBackground);
    sidebarColor = RgbValue(panelBackground);
    headingColor = RgbValue(headingBackground);
    headingText = RgbValue(Property(title, L"foreground:"));
    body = RgbValue(Property(Rule(groups, L"tasklist", false), L"background:"));
    FreeLibrary(library);
}

bool ShellTheme::DrawSidebar(HDC dc, const RECT& rect) const {
    return DrawPart(dc, rect, sidebar, sidebarColor, false);
}

bool ShellTheme::DrawHeading(HDC dc, const RECT& rect) const {
    return DrawPart(dc, rect, heading, headingColor, true);
}
