#pragma once

#include <windows.h>

class ShellTheme {
public:
    ShellTheme() = default;
    ShellTheme(const ShellTheme&) = delete;
    ShellTheme& operator=(const ShellTheme&) = delete;
    ~ShellTheme();

    void Load();
    void Clear();
    bool DrawSidebar(HDC dc, const RECT& rect) const;
    bool DrawHeading(HDC dc, const RECT& rect) const;
    COLORREF body = CLR_INVALID;
    COLORREF headingText = CLR_INVALID;

private:
    HBITMAP sidebar = nullptr;
    HBITMAP heading = nullptr;
    COLORREF sidebarColor = CLR_INVALID;
    COLORREF headingColor = CLR_INVALID;
};
