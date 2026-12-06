#include "office_style.h"

#include "capture.h"
#include "options.h"
#include "resource.h"
#include "shell_theme.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>
#include <tlhelp32.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <algorithm>
#include <cwchar>

namespace {
enum Control {
    Pick = 100, Mode, Delay, Padding, Pointer, VisiblePixels, Transparent, Shadow,
    Background, Save, Copy, Status = 112, Targets, Reload, Instructions,
    SwitchView, Settings, QuickDelay, PaddingLabel, DelayLabel, OpenFolder, More, ExitProgram, RestoreProgram
};
constexpr int CommandButtons[] = {Save, Copy, Settings, Pick, OpenFolder, SwitchView, Reload, Background, More};

enum CaptureMode { Window, Element, Area, Desktop, Taskbar };
constexpr UINT_PTR CaptureTimer = 1;
constexpr UINT_PTR TrayTimer = 2;
constexpr UINT_PTR TrayRetryTimer = 3;
constexpr UINT TrayMessage = WM_APP + 1;
constexpr UINT ShowMainMessage = WM_APP + 2;
constexpr UINT ExitSystemMenu = 0x1000;
constexpr UINT TrayIconId = 1;
constexpr int CompactWidth = 514;
constexpr int CompactHeight = 99;
constexpr int ToolbarHeight = 38;
constexpr int CompactToolbarHeight = 37;
constexpr int ToolbarSeparatorX = 307;
constexpr wchar_t CommandHover[] = L"SnapXP.CommandHover";

bool IsToolbarCommand(bool advanced, UINT id) {
    if (!advanced) return id == Pick || id == OpenFolder || id == More;
    return id == OpenFolder || id == Save || id == Copy || id == Settings || id == SwitchView;
}
constexpr int SidebarWidth = 286;
constexpr int AdvancedHeight = 559;
constexpr int AdvancedMinHeight = 549;
constexpr int CaptureGroupTop = 57;
constexpr int GroupBottomPadding = 10;
constexpr int GroupGap = 10;
constexpr int DelayTop = 333;
constexpr int DelayHeight = 22;
constexpr int CaptureGroupBottom = DelayTop + DelayHeight + GroupBottomPadding;
constexpr int AppearanceGroupTop = CaptureGroupBottom + GroupGap;
constexpr int BackgroundTop = AppearanceGroupTop + 59;
constexpr int BackgroundHeight = 26;
constexpr int AppearanceGroupBottom = BackgroundTop + BackgroundHeight + GroupBottomPadding;
constexpr int CaptureHotkey = 1;
constexpr wchar_t MainClass[] = L"SnapXP.Main";
constexpr wchar_t PickerClass[] = L"SnapXP.Picker";
constexpr wchar_t OutlineClass[] = L"SnapXP.Outline";

struct App {
    HINSTANCE instance;
    HWND main = nullptr;
    HWND picker = nullptr;
    HWND outline = nullptr;
    HWND selectionHint = nullptr;
    HWND target = nullptr;
    HFONT font = nullptr;
    HFONT headingFont = nullptr;
    HFONT groupHeadingFont = nullptr;
    HTHEME explorerTheme = nullptr;
    HTHEME buttonTheme = nullptr;
    bool highContrast = false;
    bool themed = false;
    COLORREF sidebarStart = 0;
    COLORREF sidebarEnd = 0;
    COLORREF groupColor = 0;
    HBRUSH groupBrush = nullptr;
    ShellTheme shellTheme;
    HBITMAP backdrop = nullptr;
    SIZE backdropSize = {};
    HICON icon = nullptr;
    HICON smallIcon = nullptr;
    HICON folderIcon = nullptr;
    HICON copyIcon = nullptr;
    HICON settingsIcon = nullptr;
    HICON captureIcon = nullptr;
    HIMAGELIST menuArrow = nullptr;
    HIMAGELIST buttonImages[5] = {};
    RECT bounds = {};
    POINT anchor = {};
    bool dragging = false;
    bool pending = false;
    bool screenPixels = false;
    bool includeCursor = false;
    CaptureMode mode = Window;
    COLORREF background = RGB(255, 255, 255);
    bool trayVisible = false;
    bool notificationActive = false;
    bool restoreAfterCapture = false;
    UINT taskbarCreated = 0;
    wchar_t notificationFolder[MAX_PATH] = {};
    Options options;
    WINDOWPLACEMENT originalPlacement = {};
    HWND resizedWindow = nullptr;
    Screenshot source;
    Screenshot image;
};

void StatusText(App& app, const wchar_t* text) {
    SetDlgItemTextW(app.main, Status, text);
}

bool CaptureFolder(const App& app, wchar_t (&directory)[MAX_PATH]) {
    if (!app.options.folder[0]) return DocumentsFolder(directory, true);
    lstrcpynW(directory, app.options.folder, MAX_PATH);
    const DWORD attributes = GetFileAttributesW(directory);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

void OpenDirectory(App& app, const wchar_t* directory) {
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(app.main, L"open", directory,
                                               nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
        StatusText(app, Tr(L"Не удалось открыть папку со снимками."));
    }
}

NOTIFYICONDATAW TrayData(const App& app) {
    NOTIFYICONDATAW data = {};
    data.cbSize = NOTIFYICONDATAW_V2_SIZE;
    data.hWnd = app.main;
    data.uID = TrayIconId;
    return data;
}

void ClearNotification(App& app) {
    KillTimer(app.main, TrayTimer);
    app.notificationActive = false;
}

void HideTray(App& app) {
    ClearNotification(app);
    KillTimer(app.main, TrayRetryTimer);
    if (!app.trayVisible) return;
    auto data = TrayData(app);
    Shell_NotifyIconW(NIM_DELETE, &data);
    app.trayVisible = false;
}

bool ShowTray(App& app) {
    if (app.trayVisible) return true;
    auto data = TrayData(app);
    data.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    data.uCallbackMessage = TrayMessage;
    data.hIcon = app.smallIcon ? app.smallIcon : app.icon;
    lstrcpynW(data.szTip, L"SnapXP", ARRAYSIZE(data.szTip));
    app.trayVisible = Shell_NotifyIconW(NIM_ADD, &data) != FALSE;
    return app.trayVisible;
}

void EnsureTray(App& app) {
    if (ShowTray(app)) KillTimer(app.main, TrayRetryTimer);
    else SetTimer(app.main, TrayRetryTimer, 2000, nullptr);
}

void NotifySaved(App& app, const wchar_t* directory, bool complete) {
    if (!ShowTray(app)) return;
    lstrcpynW(app.notificationFolder, directory, MAX_PATH);
    auto data = TrayData(app);
    data.uFlags = NIF_INFO;
    data.dwInfoFlags = NIIF_INFO;
    data.uTimeout = 10000;
    lstrcpynW(data.szInfoTitle, L"SnapXP", ARRAYSIZE(data.szInfoTitle));
    lstrcpynW(data.szInfo, complete ? Tr(L"Снимок сохранён. Нажмите, чтобы открыть папку.")
                                    : Tr(L"Часть снимков сохранена. Нажмите, чтобы открыть папку."),
              ARRAYSIZE(data.szInfo));
    if (Shell_NotifyIconW(NIM_MODIFY, &data)) {
        app.notificationActive = true;
        SetTimer(app.main, TrayTimer, 15000, nullptr);
    }
}

void ShowMain(App& app) {
    if (app.pending) return;
    ShowWindow(app.main, SW_RESTORE);
    SetForegroundWindow(app.main);
}

void SetBusy(App& app, bool busy) {
    app.pending = busy;
    if (busy) ShowWindow(app.main, SW_HIDE);
    else {
        EnsureTray(app);
        if (app.restoreAfterCapture) ShowMain(app);
    }
}

RECT AreaBounds(POINT start, POINT end) {
    return {std::min(start.x, end.x), std::min(start.y, end.y),
            std::max(start.x, end.x) + 1, std::max(start.y, end.y) + 1};
}

bool IsTaskbar(HWND window) {
    wchar_t kind[64] = {};
    GetClassNameW(window, kind, ARRAYSIZE(kind));
    return !lstrcmpW(kind, L"Shell_TrayWnd") || !lstrcmpW(kind, L"Shell_SecondaryTrayWnd");
}

bool IsCaptureWindow(App& app, HWND window) {
    if (!window || window == app.main || window == app.picker || window == app.outline || window == app.selectionHint ||
        window == GetShellWindow() || window == GetDesktopWindow() ||
        !IsWindowVisible(window) || IsIconic(window)) return false;
    const LONG style = GetWindowLongW(window, GWL_EXSTYLE);
    if (style & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT)) return false;
    wchar_t kind[64] = {};
    GetClassNameW(window, kind, ARRAYSIZE(kind));
    return !IsTaskbar(window) && lstrcmpW(kind, L"Progman") && lstrcmpW(kind, L"WorkerW");
}

HWND SelectedWindow(App& app) {
    const LRESULT index = SendDlgItemMessageW(app.main, Targets, LB_GETCURSEL, 0, 0);
    if (index == LB_ERR) return nullptr;
    return reinterpret_cast<HWND>(SendDlgItemMessageW(app.main, Targets, LB_GETITEMDATA, index, 0));
}

void UpdateMode(App& app) {
    const LRESULT mode = SendDlgItemMessageW(app.main, Mode, CB_GETCURSEL, 0, 0);
    const bool usesList = mode == Window && app.options.advanced;
    EnableWindow(GetDlgItem(app.main, Targets), usesList);
    EnableWindow(GetDlgItem(app.main, Reload), usesList);
    EnableWindow(GetDlgItem(app.main, VisiblePixels), mode == Window || mode == Element);
    EnableWindow(GetDlgItem(app.main, Pick), !usesList || SelectedWindow(app));
    SetDlgItemTextW(app.main, Pick, !app.options.advanced ? Tr(L"Создать") :
                    mode == Window ? Tr(L"Снять окно") : mode == Area ? Tr(L"Выделить область") :
                    mode == Desktop ? Tr(L"Снять экран") : mode == Taskbar ? Tr(L"Снять панель") : Tr(L"Выбрать элемент"));
    SetDlgItemTextW(app.main, Instructions, usesList && !SelectedWindow(app) ?
                    Tr(L"Откройте окно приложения и обновите список.") : usesList ? Tr(L"Выберите нужное окно из списка.") :
                    mode == Area ? Tr(L"Выделите область мышью. Esc — отмена.") :
                    mode == Desktop ? Tr(L"Снимок всего рабочего стола.") :
                    mode == Taskbar ? Tr(L"Снимок основной панели задач.") :
                    mode == Window ? Tr(L"Щёлкните по нужному окну. Esc — отмена.") :
                    Tr(L"Щёлкните по элементу окна. Esc — отмена."));
}

void ReloadWindows(App& app) {
    HWND previous = SelectedWindow(app);
    SendDlgItemMessageW(app.main, Targets, LB_RESETCONTENT, 0, 0);
    int selected = -1;
    for (HWND window = GetTopWindow(nullptr); window; window = GetWindow(window, GW_HWNDNEXT)) {
        if (!IsCaptureWindow(app, window)) continue;
        wchar_t title[256];
        if (!GetWindowTextW(window, title, ARRAYSIZE(title))) continue;
        const LRESULT index = SendDlgItemMessageW(app.main, Targets, LB_ADDSTRING, 0,
                                                  reinterpret_cast<LPARAM>(title));
        if (index < 0) continue;
        SendDlgItemMessageW(app.main, Targets, LB_SETITEMDATA, index, reinterpret_cast<LPARAM>(window));
        if (window == previous) selected = static_cast<int>(index);
    }
    const LRESULT count = SendDlgItemMessageW(app.main, Targets, LB_GETCOUNT, 0, 0);
    if (count > 0) SendDlgItemMessageW(app.main, Targets, LB_SETCURSEL, std::max(0, selected), 0);
    UpdateMode(app);
}

HWND WindowAt(App& app, POINT point, RECT& bounds) {
    for (HWND window = GetTopWindow(nullptr); window; window = GetWindow(window, GW_HWNDNEXT)) {
        const bool shellElement = app.mode == Element && IsWindowVisible(window) && IsTaskbar(window);
        if ((!shellElement && !IsCaptureWindow(app, window)) || !GetWindowRect(window, &bounds) ||
            !PtInRect(&bounds, point)) continue;
        HRGN region = CreateRectRgn(0, 0, 0, 0);
        const bool inside = !region || GetWindowRgn(window, region) == ERROR ||
                            PtInRegion(region, point.x - bounds.left, point.y - bounds.top);
        if (region) DeleteObject(region);
        if (!inside) continue;
        if (app.mode == Element) {
            for (;;) {
                POINT client = point;
                ScreenToClient(window, &client);
                HWND child = ChildWindowFromPointEx(window, client, CWP_SKIPINVISIBLE | CWP_SKIPTRANSPARENT);
                if (!child || child == window) break;
                window = child;
            }
            RECT element;
            if (GetWindowRect(window, &element)) IntersectRect(&bounds, &bounds, &element);
        }
        return window;
    }
    SetRectEmpty(&bounds);
    return nullptr;
}

void ShowOutline(App& app, const RECT& rect) {
    if (IsRectEmpty(&rect)) {
        ShowWindow(app.outline, SW_HIDE);
        return;
    }
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    HRGN frame = CreateRectRgn(0, 0, width + 4, height + 4);
    HRGN hole = CreateRectRgn(3, 3, width + 1, height + 1);
    if (!frame || !hole || CombineRgn(frame, frame, hole, RGN_DIFF) == ERROR ||
        !SetWindowRgn(app.outline, frame, FALSE)) {
        if (frame) DeleteObject(frame);
        ShowWindow(app.outline, SW_HIDE);
    } else {
        SetWindowPos(app.outline, HWND_TOPMOST, rect.left - 2, rect.top - 2,
                     width + 4, height + 4, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (hole) DeleteObject(hole);
}

void UpdateSelection(App& app, POINT point) {
    RECT bounds = {};
    if (app.mode != Area) app.target = WindowAt(app, point, bounds);
    else if (app.dragging) bounds = AreaBounds(app.anchor, point);
    if (!EqualRect(&app.bounds, &bounds)) {
        app.bounds = bounds;
        ShowOutline(app, bounds);
    }
}

bool Checked(App& app, int id) {
    return IsDlgButtonChecked(app.main, id) == BST_CHECKED;
}

UINT Number(App& app, int id, UINT maximum) {
    return std::min(GetDlgItemInt(app.main, id, nullptr, FALSE), maximum);
}

Appearance Looks(App& app, FrameStyle style = CurrentFrame) {
    Appearance appearance = {Number(app, Padding, 256), Checked(app, Shadow),
                             Checked(app, Transparent), app.background,
                             app.options.centered ? app.options.canvasWidth : 0,
                             app.options.centered ? app.options.canvasHeight : 0, false};
    if (style != CurrentFrame) {
        appearance.transparent = style == TransparentFrame || style == MaskFrame;
        appearance.background = style == DarkFrame ? RGB(32, 32, 32) : RGB(255, 255, 255);
        appearance.mask = style == MaskFrame;
        if (appearance.mask) appearance.shadow = false;
    }
    return appearance;
}

void CaptureName(const App& app, wchar_t (&name)[81]) {
    const wchar_t* fallback = app.mode == Area ? L"region" : app.mode == Desktop ? L"desktop" : L"window";
    lstrcpynW(name, fallback, ARRAYSIZE(name));
    DWORD pid = 0;
    if (app.target) GetWindowThreadProcessId(app.target, &pid);
    if (!pid) return;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);
    for (BOOL item = Process32FirstW(snapshot, &entry); item; item = Process32NextW(snapshot, &entry)) {
        if (entry.th32ProcessID != pid) continue;
        wchar_t* extension = wcsrchr(entry.szExeFile, L'.');
        if (extension && !lstrcmpiW(extension, L".exe")) *extension = L'\0';
        if (entry.szExeFile[0]) lstrcpynW(name, entry.szExeFile, ARRAYSIZE(name));
        break;
    }
    CloseHandle(snapshot);
    for (wchar_t& ch : name) {
        if (!ch) break;
        if (ch < 32 || wcschr(L"<>:\"/\\|?*", ch)) ch = L'_';
    }
}

bool SaveVariant(Gdiplus::Bitmap& image, const wchar_t* directory, const wchar_t* stem) {
    wchar_t path[MAX_PATH];
    for (unsigned index = 0; index < 100; ++index) {
        const int length = index ? swprintf(path, ARRAYSIZE(path), L"%ls\\%ls-%u.png", directory, stem, index + 1)
                                 : swprintf(path, ARRAYSIZE(path), L"%ls\\%ls.png", directory, stem);
        if (length < 0 || length >= MAX_PATH) return false;
        HANDLE reserved = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (reserved == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_EXISTS) continue;
            return false;
        }
        CloseHandle(reserved);
        if (SavePng(image, path)) return true;
        DeleteFileW(path);
        return false;
    }
    return false;
}

bool ExportVariants(App& app) {
    wchar_t directory[MAX_PATH];
    if (!CaptureFolder(app, directory)) return false;

    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t process[81];
    CaptureName(app, process);
    const wchar_t* labels[] = {L"", L"-light", L"-dark", L"-transparent", L"-mask"};
    bool allSaved = true;
    bool anySaved = false;
    for (int i = 0; i <= MaskFrame; ++i) {
        if (!(app.options.frames & (1u << i))) continue;
        wchar_t stem[128];
        swprintf(stem, ARRAYSIZE(stem), L"%04u-%02u-%02u_%02u-%02u-%02u-%03u-%ls%ls",
                 now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
                 now.wMilliseconds, process, labels[i]);
        auto image = Compose(*app.source, Looks(app, static_cast<FrameStyle>(i)));
        const bool saved = image && SaveVariant(*image, directory, stem);
        anySaved |= saved;
        allSaved &= saved;
    }
    if (anySaved) NotifySaved(app, directory, allSaved);
    return anySaved && allSaved;
}

void RestoreWindow(App& app) {
    if (IsWindow(app.resizedWindow)) SetWindowPlacement(app.resizedWindow, &app.originalPlacement);
    app.resizedWindow = nullptr;
}

void ResizeTarget(App& app) {
    if (app.mode != Window || !app.options.width || !app.options.height ||
        IsZoomed(app.target) || !(GetWindowLongW(app.target, GWL_STYLE) & WS_THICKFRAME)) return;
    app.originalPlacement.length = sizeof(app.originalPlacement);
    if (!GetWindowPlacement(app.target, &app.originalPlacement)) return;
    if (SetWindowPos(app.target, nullptr, 0, 0, app.options.width, app.options.height,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS)) {
        app.resizedWindow = app.target;
    }
}

class CaptureEffects {
public:
    explicit CaptureEffects(const Options& options) {
        if (options.standardSmoothing &&
            SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &smoothing, 0) &&
            smoothing == FE_FONTSMOOTHINGCLEARTYPE) {
            changedSmoothing = SystemParametersInfoW(SPI_SETFONTSMOOTHINGTYPE, 0,
                reinterpret_cast<void*>(static_cast<UINT_PTR>(FE_FONTSMOOTHINGSTANDARD)), SPIF_SENDCHANGE);
        }
        BOOL shadows = FALSE;
        if (options.noSystemShadow && SystemParametersInfoW(SPI_GETDROPSHADOW, 0, &shadows, 0) && shadows) {
            changedShadow = SystemParametersInfoW(SPI_SETDROPSHADOW, 0, nullptr, SPIF_SENDCHANGE);
        }
    }

    ~CaptureEffects() {
        if (changedShadow) SystemParametersInfoW(SPI_SETDROPSHADOW, 0, reinterpret_cast<void*>(1), SPIF_SENDCHANGE);
        if (changedSmoothing) SystemParametersInfoW(SPI_SETFONTSMOOTHINGTYPE, 0,
            reinterpret_cast<void*>(static_cast<UINT_PTR>(smoothing)), SPIF_SENDCHANGE);
    }

private:
    UINT smoothing = 0;
    bool changedSmoothing = false;
    bool changedShadow = false;
};

void RefreshImage(App& app) {
    app.image.reset();
    if (app.source) {
        app.image = Compose(*app.source, Looks(app));
    }
    EnableWindow(GetDlgItem(app.main, Save), !!app.image);
    EnableWindow(GetDlgItem(app.main, Copy), !!app.image);
    EnableWindow(GetDlgItem(app.main, Background), !Checked(app, Transparent));
    if (app.image) {
        wchar_t size[64];
        swprintf(size, 64, Tr(L"%u × %u пикс."), app.image->GetWidth(), app.image->GetHeight());
        StatusText(app, size);
    } else {
        StatusText(app, app.source ? Tr(L"Холст слишком мал или снимок не удалось оформить.") : Tr(L"Выберите режим захвата."));
    }
    InvalidateRect(app.main, nullptr, FALSE);
}

void SetFrameActivation(HWND window, bool active) {
    DWORD_PTR result;
    SendMessageTimeoutW(window, WM_NCACTIVATE, active, 0, SMTO_ABORTIFHUNG, 300, &result);
}

RECT VirtualScreen() {
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}

void FinishCapture(App& app) {
    KillTimer(app.main, CaptureTimer);
    RECT bounds = app.bounds;
    Screenshot captured;
    if (app.mode == Area || app.mode == Desktop ||
        (IsWindow(app.target) && IsWindowVisible(app.target) && !IsIconic(app.target) &&
         GetWindowRect(app.target, &bounds))) {
        CaptureEffects effects(app.options);
        const bool customFrame = app.mode == Window && !app.screenPixels && app.options.titleState;
        if (customFrame) SetFrameActivation(app.target, app.options.titleState == 1);
        const HWND root = app.target ? GetAncestor(app.target, GA_ROOT) : nullptr;
        const bool shellElement = IsTaskbar(root);
        RECT rootBounds;
        const RECT visibleScreen = VirtualScreen();
        const bool shellVisible = shellElement && GetWindowRect(root, &rootBounds) &&
                                  IntersectRect(&rootBounds, &rootBounds, &visibleScreen) &&
                                  std::min(rootBounds.right - rootBounds.left, rootBounds.bottom - rootBounds.top) > 4 &&
                                  IntersectRect(&bounds, &bounds, &rootBounds);
        if (!shellElement || shellVisible) {
            captured = Capture(app.target, bounds, app.screenPixels || shellElement, app.includeCursor);
        }
        if (customFrame) SetFrameActivation(app.target, GetForegroundWindow() == app.target);
    }
    RestoreWindow(app);
    SetBusy(app, false);
    ReloadWindows(app);
    if (!captured) {
        StatusText(app, app.mode == Taskbar ? Tr(L"Снимок не получен. Покажите панель задач и попробуйте ещё раз.")
                                            : Tr(L"Снимок не получен. Попробуйте режим «Видимые пиксели экрана»."));
        return;
    }
    app.source = std::move(captured);
    RefreshImage(app);
    const bool copy = app.options.copyAfterCapture || app.options.output == ClipboardOutput;
    const bool copied = copy && app.image && CopyImage(app.main, *app.image);
    const wchar_t* clipboardStatus = copied ? Tr(L"Снимок скопирован.") : Tr(L"Буфер обмена недоступен.");
    if (app.options.output == DiskOutput) {
        std::wstring status = ExportVariants(app) ? Tr(L"PNG сохранён в выбранную папку.")
                                                  : Tr(L"Не все PNG удалось сохранить.");
        if (copy) {
            status += L" ";
            status += clipboardStatus;
        }
        StatusText(app, status.c_str());
    } else if (copy) {
        StatusText(app, clipboardStatus);
    }
}

void ShowSelectionHint(App& app) {
    if (!app.selectionHint) return;
    const wchar_t* text = app.mode == Area ? Tr(L"Протяните рамку мышью. Esc — отмена.") :
                          app.mode == Element ? Tr(L"Щёлкните по элементу. Esc — отмена.") :
                                                Tr(L"Щёлкните по окну. Esc — отмена.");
    SetWindowTextW(app.selectionHint, text);
    POINT cursor = {};
    GetCursorPos(&cursor);
    MONITORINFO monitor = {};
    monitor.cbSize = sizeof(monitor);
    const RECT work = GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor)
        ? monitor.rcWork : VirtualScreen();
    SIZE size = {360, 20};
    if (HDC dc = GetDC(app.selectionHint)) {
        const HGDIOBJ font = SelectObject(dc, app.font);
        GetTextExtentPoint32W(dc, text, lstrlenW(text), &size);
        SelectObject(dc, font);
        ReleaseDC(app.selectionHint, dc);
    }
    const int width = std::min(work.right - work.left, size.cx + 28);
    SetWindowPos(app.selectionHint, HWND_TOPMOST, work.left + (work.right - work.left - width) / 2,
                 work.top + 16, width, size.cy + 16, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void EndSelection(App& app, bool accepted) {
    ShowWindow(app.selectionHint, SW_HIDE);
    ShowWindow(app.outline, SW_HIDE);
    ShowWindow(app.picker, SW_HIDE);
    if (!accepted || IsRectEmpty(&app.bounds)) {
        SetBusy(app, false);
        return;
    }
    HideTray(app);
    ResizeTarget(app);
    const UINT delay = Number(app, Delay, 30) * 1000;
    // Allow the desktop to repaint after removing the picker.
    if (!SetTimer(app.main, CaptureTimer, delay + 120, nullptr)) FinishCapture(app);
}

void BeginSelection(App& app, HWND activeWindow = nullptr) {
    if (app.pending || !IsWindowEnabled(app.main)) return;
    app.restoreAfterCapture = IsWindowVisible(app.main) && !IsIconic(app.main);
    const LRESULT selection = SendDlgItemMessageW(app.main, Mode, CB_GETCURSEL, 0, 0);
    app.mode = activeWindow || selection == CB_ERR ? Window : static_cast<CaptureMode>(selection);
    app.target = nullptr;
    app.dragging = false;
    SetRectEmpty(&app.bounds);
    app.screenPixels = app.mode == Area || app.mode == Desktop || Checked(app, VisiblePixels);
    app.includeCursor = Checked(app, Pointer);
    if (app.mode == Taskbar) {
        app.target = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (!app.target || !IsWindowVisible(app.target) || !GetWindowRect(app.target, &app.bounds) ||
            std::min(app.bounds.right - app.bounds.left, app.bounds.bottom - app.bounds.top) <= 4) {
            StatusText(app, Tr(L"Панель задач скрыта. Покажите её перед съёмкой."));
            return;
        }
        SetBusy(app, true);
        EndSelection(app, true);
        return;
    }
    if (app.mode == Desktop) {
        app.bounds = VirtualScreen();
        SetBusy(app, true);
        EndSelection(app, true);
        return;
    }
    if (app.mode == Window && (activeWindow || app.options.advanced)) {
        app.target = activeWindow ? activeWindow : SelectedWindow(app);
        if (!IsCaptureWindow(app, app.target) || !GetWindowRect(app.target, &app.bounds)) {
            ReloadWindows(app);
            StatusText(app, Tr(L"Окно закрылось или свёрнуто. Выберите другое окно."));
            return;
        }
        SetBusy(app, true);
        if (app.screenPixels) SetForegroundWindow(app.target);
        EndSelection(app, true);
        return;
    }
    app.pending = true;
    SetWindowPos(app.picker, HWND_TOPMOST, GetSystemMetrics(SM_XVIRTUALSCREEN),
                 GetSystemMetrics(SM_YVIRTUALSCREEN), GetSystemMetrics(SM_CXVIRTUALSCREEN),
                 GetSystemMetrics(SM_CYVIRTUALSCREEN), SWP_SHOWWINDOW);
    SetForegroundWindow(app.picker);
    ShowWindow(app.main, SW_HIDE);
    SetCapture(app.picker);
    ShowSelectionHint(app);
    POINT point;
    if (GetCursorPos(&point)) UpdateSelection(app, point);
}

LRESULT CALLBACK PickerProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    if (!app) return DefWindowProcW(hwnd, message, wParam, lParam);
    switch (message) {
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
        POINT point = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ClientToScreen(hwnd, &point);
        if (message == WM_LBUTTONDOWN && app->mode == Area) {
            ShowWindow(app->selectionHint, SW_HIDE);
            app->dragging = true;
            app->anchor = point;
        }
        UpdateSelection(*app, point);
        if (message == WM_LBUTTONUP && (app->mode != Area || app->dragging)) {
            if (!IsRectEmpty(&app->bounds)) {
                if (GetCapture() == hwnd) ReleaseCapture();
                if (app->screenPixels && app->target) {
                    const HWND root = GetAncestor(app->target, GA_ROOT);
                    if (!IsTaskbar(root)) SetForegroundWindow(root);
                }
                EndSelection(*app, true);
            } else if (app->mode == Area) {
                app->dragging = false;
                ShowSelectionHint(*app);
            }
        }
        return 0;
    }
    case WM_RBUTTONUP:
    case WM_KEYDOWN:
        if (message == WM_RBUTTONUP || wParam == VK_ESCAPE) {
            if (GetCapture() == hwnd) ReleaseCapture();
            EndSelection(*app, false);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

HICON ShellIcon(int index, bool small) {
    wchar_t path[MAX_PATH];
    const wchar_t library[] = L"\\shell32.dll";
    const UINT length = GetSystemDirectoryW(path, MAX_PATH);
    if (!length || length + ARRAYSIZE(library) > MAX_PATH) return nullptr;
    std::copy(library, library + ARRAYSIZE(library), path + length);
    HICON icon = nullptr;
    ExtractIconExW(path, index, small ? nullptr : &icon, small ? &icon : nullptr, 1);
    return icon;
}

HIMAGELIST AddMenuArrow(HWND button) {
    constexpr int width = 9;
    constexpr int height = 7;
    const HDC screen = GetDC(nullptr);
    if (!screen) return nullptr;

    const HDC dc = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    ReleaseDC(nullptr, screen);
    HIMAGELIST images = nullptr;
    if (dc && bitmap) {
        const HGDIOBJ original = SelectObject(dc, bitmap);
        if (original) {
            const COLORREF ink = GetSysColor(COLOR_BTNTEXT);
            const COLORREF mask = ink ^ RGB(255, 255, 255);
            SetBkColor(dc, mask);
            const RECT bounds = {0, 0, width, height};
            ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &bounds, nullptr, 0, nullptr);
            SetDCBrushColor(dc, ink);
            const POINT vertices[] = {{1, 2}, {8, 2}, {4, 6}};
            const HRGN arrow = CreatePolygonRgn(vertices, ARRAYSIZE(vertices), WINDING);
            if (arrow) {
                FillRgn(dc, arrow, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
                DeleteObject(arrow);
            }
            SelectObject(dc, original);
            if (arrow) {
                images = ImageList_Create(width, height, ILC_COLOR24 | ILC_MASK, 1, 0);
                if (images && ImageList_AddMasked(images, bitmap, mask) >= 0) {
                    BUTTON_IMAGELIST style = {images, {0, 0, 7, 0}, BUTTON_IMAGELIST_ALIGN_RIGHT};
                    SendMessageW(button, BCM_SETIMAGELIST, 0, reinterpret_cast<LPARAM>(&style));
                } else if (images) {
                    ImageList_Destroy(images);
                    images = nullptr;
                }
            }
        }
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    return images;
}

LRESULT CALLBACK CommandButtonProc(HWND button, UINT message, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR subclass, DWORD_PTR) {
    if (message == WM_ERASEBKGND && (GetWindowLongW(button, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW) {
        return TRUE;
    }
    if (message == WM_MOUSEMOVE &&
        (GetWindowLongW(button, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW &&
        !GetPropW(button, CommandHover)) {
        TRACKMOUSEEVENT tracking = {sizeof(tracking), TME_LEAVE, button, 0};
        if (TrackMouseEvent(&tracking) && SetPropW(button, CommandHover, button)) {
            InvalidateRect(button, nullptr, FALSE);
        }
    }
    if (message == WM_MOUSELEAVE && RemovePropW(button, CommandHover)) {
        InvalidateRect(button, nullptr, FALSE);
    }
    if (message == WM_NCDESTROY) {
        RemovePropW(button, CommandHover);
        RemoveWindowSubclass(button, CommandButtonProc, subclass);
    }
    return DefSubclassProc(button, message, wParam, lParam);
}

HWND ControlAt(App& app, const wchar_t* type, const wchar_t* text, DWORD style,
               int id, int x, int y, int width, int height) {
    HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style, x, y, width, height,
                                   app.main, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   app.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(app.font), TRUE);
    return control;
}

void AddControls(App& app) {
    HWND mode = ControlAt(app, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, Mode, 20, 92, 250, 140);
    for (const wchar_t* label : {Tr(L"Окно приложения"), Tr(L"Элемент окна"), Tr(L"Область экрана"), Tr(L"Весь экран"), Tr(L"Панель задач")}) {
        SendMessageW(mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
    }
    SendMessageW(mode, CB_SETCURSEL, 0, 0);
    ControlAt(app, L"STATIC", L"", 0, Instructions, 20, 121, 250, 20);
    ControlAt(app, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_TABSTOP,
              Targets, 20, 143, 250, 99);
    ControlAt(app, L"BUTTON", Tr(L"Обновить"), WS_TABSTOP, Reload, 20, 250, 84, 27);
    ControlAt(app, L"BUTTON", Tr(L"Снять окно"), BS_DEFPUSHBUTTON | WS_TABSTOP, Pick, 112, 250, 158, 27);

    ControlAt(app, L"BUTTON", Tr(L"Видимые пиксели экрана"), BS_AUTOCHECKBOX | WS_TABSTOP,
              VisiblePixels, 20, 286, 250, 21);
    ControlAt(app, L"BUTTON", Tr(L"Включить указатель мыши"), BS_AUTOCHECKBOX | WS_TABSTOP,
              Pointer, 20, 310, 250, 21);
    ControlAt(app, L"STATIC", Tr(L"Задержка, с"), 0, DelayLabel, 20, DelayTop + 3, 82, 17);
    HWND delay = ControlAt(app, L"EDIT", L"0", WS_TABSTOP | WS_BORDER | ES_NUMBER,
                           Delay, 108, DelayTop, 46, DelayHeight);
    SendMessageW(delay, EM_SETLIMITTEXT, 2, 0);

    ControlAt(app, L"BUTTON", Tr(L"Прозрачный фон"), BS_AUTOCHECKBOX | WS_TABSTOP,
              Transparent, 20, AppearanceGroupTop + 29, 135, 23);
    ControlAt(app, L"BUTTON", Tr(L"Тень"), BS_AUTOCHECKBOX | WS_TABSTOP, Shadow, 160, AppearanceGroupTop + 29, 104, 23);
    ControlAt(app, L"STATIC", Tr(L"Отступ, пикс."), 0, PaddingLabel, 20, BackgroundTop + 4, 84, 20);
    HWND padding = ControlAt(app, L"EDIT", L"0", WS_TABSTOP | WS_BORDER | ES_NUMBER,
                             Padding, 108, BackgroundTop + 1, 46, 22);
    SendMessageW(padding, EM_SETLIMITTEXT, 3, 0);
    ControlAt(app, L"BUTTON", Tr(L"Цвет фона"), WS_TABSTOP, Background, 160, BackgroundTop, 110, BackgroundHeight);

    ControlAt(app, L"BUTTON", Tr(L"Сохранить PNG…"), WS_TABSTOP, Save, 0, 0, 136, 28);
    ControlAt(app, L"BUTTON", Tr(L"Копировать"), WS_TABSTOP, Copy, 0, 0, 112, 28);
    ControlAt(app, L"STATIC", L"", SS_ENDELLIPSIS, Status, 0, 0, 380, 19);
    CheckDlgButton(app.main, Transparent, BST_CHECKED);
    ControlAt(app, L"BUTTON", Tr(L"Расширенный вид"), WS_TABSTOP, SwitchView, 0, 0, 127, 26);
    ControlAt(app, L"BUTTON", Tr(L"Настройки…"), WS_TABSTOP, Settings, 0, 0, 104, 26);
    ControlAt(app, L"BUTTON", Tr(L"Папка"), WS_TABSTOP, OpenFolder, 0, 0, 72, 26);
    HWND more = ControlAt(app, L"BUTTON", Tr(L"Ещё"), WS_TABSTOP, More, 0, 0, 70, 26);
    app.menuArrow = AddMenuArrow(more);
    HWND quick = ControlAt(app, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP,
                           QuickDelay, 0, 0, 100, 120);
    for (const wchar_t* delay : {Tr(L"Без задержки"), Tr(L"1 секунда"), Tr(L"2 секунды"), Tr(L"3 секунды"), Tr(L"5 секунд"), Tr(L"Своя задержка")}) {
        SendMessageW(quick, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(delay));
    }
    const HICON icons[] = {app.folderIcon, app.copyIcon, app.settingsIcon, app.captureIcon, app.folderIcon};
    for (int id : CommandButtons) SetWindowSubclass(GetDlgItem(app.main, id), CommandButtonProc, 1, 0);
    for (size_t i = 0; i < ARRAYSIZE(icons); ++i) {
        if (!icons[i]) continue;
        HIMAGELIST images = ImageList_Create(GetSystemMetrics(SM_CXSMICON),
                                             GetSystemMetrics(SM_CYSMICON),
                                             ILC_COLOR32 | ILC_MASK, 1, 0);
        if (!images) continue;
        app.buttonImages[i] = images;
        if (ImageList_AddIcon(images, icons[i]) >= 0) {
            BUTTON_IMAGELIST layout = {images, {6, 0, 3, 0}, BUTTON_IMAGELIST_ALIGN_LEFT};
            SendDlgItemMessageW(app.main, CommandButtons[i], BCM_SETIMAGELIST, 0,
                                reinterpret_cast<LPARAM>(&layout));
        }
    }
    ReloadWindows(app);
    RefreshImage(app);
}

void ExportPng(App& app) {
    wchar_t path[MAX_PATH] = L"SnapXP.png";
    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = app.main;
    wchar_t filter[64] = {};
    lstrcpyW(filter, Tr(L"Изображение PNG (*.png)"));
    lstrcpyW(filter + lstrlenW(filter) + 1, L"*.png");
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = L"png";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetSaveFileNameW(&dialog)) {
        const bool saved = SavePng(*app.image, path);
        StatusText(app, saved ? Tr(L"PNG сохранён.") : Tr(L"Не удалось сохранить PNG."));
        if (saved && dialog.nFileOffset) {
            path[dialog.nFileOffset] = L'\0';
            NotifySaved(app, path, true);
        }
    }
}

void ChooseBackground(App& app) {
    static COLORREF custom[16] = {};
    CHOOSECOLORW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = app.main;
    dialog.rgbResult = app.background;
    dialog.lpCustColors = custom;
    dialog.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&dialog)) {
        app.background = dialog.rgbResult;
        RefreshImage(app);
    }
}

void SyncQuickDelay(App& app) {
    const UINT delay = Number(app, Delay, 30);
    const int index = delay <= 3 ? static_cast<int>(delay) : delay == 5 ? 4 : 5;
    SendDlgItemMessageW(app.main, QuickDelay, CB_SETCURSEL, index, 0);
}

void ApplyOptions(App& app) {
    SetDlgItemInt(app.main, Delay, app.options.delay, FALSE);
    CheckDlgButton(app.main, Pointer, app.options.pointer ? BST_CHECKED : BST_UNCHECKED);
    SyncQuickDelay(app);
    RefreshImage(app);
}

void Layout(App& app, const RECT& client) {
    const int bottom = client.bottom;
    if (app.options.advanced) {
        MoveWindow(GetDlgItem(app.main, Mode), 20, 92, 246, 145, TRUE);
        MoveWindow(GetDlgItem(app.main, Targets), 20, 143, 246, 99, TRUE);
        MoveWindow(GetDlgItem(app.main, Pick), 112, 250, 154, 27, TRUE);
        MoveWindow(GetDlgItem(app.main, OpenFolder), 8, 7, 73, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, Save), 83, 7, 128, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, Copy), 213, 7, 91, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, Settings), 311, 7, 103, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, SwitchView), client.right - 116, 7, 108, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, Status), SidebarWidth + 14, bottom - 31,
                   std::max(1L, client.right - SidebarWidth - 27), 19, TRUE);
    } else {
        MoveWindow(GetDlgItem(app.main, Pick), 8, 7, 77, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, Mode), 90, 8, 129, 130, TRUE);
        MoveWindow(GetDlgItem(app.main, QuickDelay), 224, 8, 106, 130, TRUE);
        MoveWindow(GetDlgItem(app.main, OpenFolder), 335, 7, 83, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, More), 423, 7, 72, 24, TRUE);
        MoveWindow(GetDlgItem(app.main, Status), 8, 41, client.right - 16, 19, TRUE);
    }
}

bool UseOfficeStyle(const App& app) {
    return app.options.officeStyle && app.themed;
}

bool PaintCustomView(const App& app) {
    return app.options.advanced || UseOfficeStyle(app);
}

void UpdateCommandStyles(App& app) {
    // Let USER32 compose the parent and child controls together on XP.
    const LONG style = GetWindowLongW(app.main, GWL_EXSTYLE);
    const LONG nextStyle = PaintCustomView(app) ? style | WS_EX_COMPOSITED : style & ~WS_EX_COMPOSITED;
    if (style != nextStyle) SetWindowLongW(app.main, GWL_EXSTYLE, nextStyle);
    for (int id : CommandButtons) {
        HWND button = GetDlgItem(app.main, id);
        RemovePropW(button, CommandHover);
        SendMessageW(button, BM_SETSTYLE, PaintCustomView(app) ? BS_OWNERDRAW :
                     id == Pick ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON, TRUE);
    }
}

void DiscardBackdrop(App& app);
void ResetViewTheme(App& app);

void ApplyView(App& app) {
    DiscardBackdrop(app);
    UpdateCommandStyles(app);
    for (int id : {QuickDelay, More}) ShowWindow(GetDlgItem(app.main, id), app.options.advanced ? SW_HIDE : SW_SHOW);
    for (int id : {Targets, Reload, Instructions, VisiblePixels, Pointer, DelayLabel, Delay,
                   Transparent, Shadow, PaddingLabel, Padding, Background, Save, Copy, Settings, SwitchView}) {
        ShowWindow(GetDlgItem(app.main, id), app.options.advanced ? SW_SHOW : SW_HIDE);
    }
    SetDlgItemTextW(app.main, SwitchView, app.options.advanced ? Tr(L"Простой вид") : Tr(L"Расширенный вид"));
    if (IsZoomed(app.main)) ShowWindow(app.main, SW_RESTORE);
    SetWindowPos(app.main, nullptr, 0, 0, app.options.advanced ? 760 : CompactWidth,
                 app.options.advanced ? AdvancedHeight : CompactHeight,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    RECT client;
    GetClientRect(app.main, &client);
    Layout(app, client);
    UpdateMode(app);
    InvalidateRect(app.main, nullptr, TRUE);
}

void ShowMoreMenu(App& app) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, SwitchView, Tr(L"Расширенный вид"));
    AppendMenuW(menu, MF_STRING, Settings, Tr(L"Настройки…"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const UINT exportFlags = MF_STRING | (app.image ? MF_ENABLED : MF_GRAYED);
    AppendMenuW(menu, exportFlags, Save, Tr(L"Сохранить PNG…"));
    AppendMenuW(menu, exportFlags, Copy, Tr(L"Копировать"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ExitProgram, Tr(L"Выйти из SnapXP"));
    RECT anchor;
    GetWindowRect(GetDlgItem(app.main, More), &anchor);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTALIGN, anchor.right,
                                       anchor.bottom, 0, app.main, nullptr);
    DestroyMenu(menu);
    if (command) PostMessageW(app.main, WM_COMMAND, MAKEWPARAM(command, 0), 0);
}

void ShowTrayMenu(App& app) {
    const HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, RestoreProgram, Tr(L"Открыть SnapXP"));
    AppendMenuW(menu, MF_STRING, OpenFolder, Tr(L"Папка снимков"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ExitProgram, Tr(L"Выйти из SnapXP"));
    SetMenuDefaultItem(menu, RestoreProgram, FALSE);
    POINT cursor;
    GetCursorPos(&cursor);
    SetForegroundWindow(app.main);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                       cursor.x, cursor.y, 0, app.main, nullptr);
    DestroyMenu(menu);
    PostMessageW(app.main, WM_NULL, 0, 0);
    if (command) PostMessageW(app.main, WM_COMMAND, MAKEWPARAM(command, 0), 0);
}

void OpenSettings(App& app) {
    const Language previous = app.options.language;
    const bool previousStyle = app.options.officeStyle;
    if (EditOptions(app.main, app.instance, app.options, CaptureHotkey, app.icon)) {
        if (app.options.language != previous) {
            SetInterfaceLanguage(app.options.language);
            TranslateWindowLabels(app.main);
            TranslateCombo(GetDlgItem(app.main, Mode));
            TranslateCombo(GetDlgItem(app.main, QuickDelay));
            if (HMENU system = GetSystemMenu(app.main, FALSE)) {
                ModifyMenuW(system, ExitSystemMenu, MF_BYCOMMAND | MF_STRING,
                            ExitSystemMenu, Tr(L"Выйти из SnapXP"));
            }
            UpdateMode(app);
            RedrawWindow(app.main, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        }
        if (previousStyle != !!app.options.officeStyle) ResetViewTheme(app);
        ApplyOptions(app);
        SaveOptions(app.options);
    }
}

void Label(HDC dc, HFONT font, const wchar_t* text, int x, int y, COLORREF color) {
    const HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    TextOutW(dc, x, y, text, lstrlenW(text));
    SelectObject(dc, old);
}

COLORREF SampleGroup(HWND window, HTHEME theme, COLORREF fallback) {
    if (!theme) return fallback;
    const HDC screen = GetDC(window);
    if (!screen) return fallback;
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP image = CreateCompatibleBitmap(screen, 32, 32);
    if (memory && image) {
        const HGDIOBJ original = SelectObject(memory, image);
        if (original) {
            const RECT sample = {0, 0, 32, 32};
            FillRect(memory, &sample, GetSysColorBrush(COLOR_BTNFACE));
            if (SUCCEEDED(DrawThemeBackground(theme, memory, EBP_NORMALGROUPBACKGROUND, 0, &sample, nullptr))) {
                const COLORREF color = GetPixel(memory, 16, 16);
                if (color != CLR_INVALID) fallback = color;
            }
            SelectObject(memory, original);
        }
    }
    if (image) DeleteObject(image);
    if (memory) DeleteDC(memory);
    ReleaseDC(window, screen);
    return fallback;
}

void DiscardBackdrop(App& app) {
    if (app.backdrop) DeleteObject(app.backdrop);
    app.backdrop = nullptr;
    app.backdropSize = {};
}

void ResetViewTheme(App& app) {
    DiscardBackdrop(app);
    if (app.explorerTheme) CloseThemeData(app.explorerTheme);
    if (app.buttonTheme) CloseThemeData(app.buttonTheme);
    app.buttonTheme = nullptr;
    app.explorerTheme = nullptr;
    app.highContrast = HighContrastEnabled();
    app.themed = IsThemeActive() && !app.highContrast;
    if (app.themed) app.shellTheme.Load();
    else app.shellTheme.Clear();
    app.sidebarStart = GetSysColor(COLOR_ACTIVECAPTION);
    app.sidebarEnd = GetSysColor(COLOR_GRADIENTACTIVECAPTION);
    if (app.themed) {
        app.explorerTheme = OpenThemeData(app.main, L"ExplorerBar");
        app.buttonTheme = OpenThemeData(app.main, L"Button");
        if (HTHEME frame = OpenThemeData(app.main, L"Window")) {
            COLORREF shade;
            if (SUCCEEDED(GetThemeColor(frame, WP_CAPTION, CS_ACTIVE, TMT_GRADIENTCOLOR1, &shade))) {
                app.sidebarStart = shade;
            }
            if (SUCCEEDED(GetThemeColor(frame, WP_CAPTION, CS_ACTIVE, TMT_GRADIENTCOLOR2, &shade))) {
                app.sidebarEnd = shade;
            }
            CloseThemeData(frame);
        }
    }
    const COLORREF defaultGroup = app.themed ? Blend(GetSysColor(COLOR_BTNFACE), app.sidebarStart, 10)
                                              : GetSysColor(COLOR_BTNFACE);
    app.groupColor = app.shellTheme.body != CLR_INVALID ? app.shellTheme.body :
                     SampleGroup(app.main, app.explorerTheme, defaultGroup);
    if (app.groupBrush) DeleteObject(app.groupBrush);
    app.groupBrush = CreateSolidBrush(app.groupColor);
    UpdateCommandStyles(app);
    RedrawWindow(app.main, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

COLORREF PartColor(HTHEME theme, int part, int property, int systemColor) {
    COLORREF color;
    if (theme && SUCCEEDED(GetThemeColor(theme, part, 0, property, &color))) return color;
    return GetSysColor(systemColor);
}

void ThemeSurface(HTHEME theme, HDC dc, int part, const RECT& bounds, int fallback) {
    if (!theme || FAILED(DrawThemeBackground(theme, dc, part, 0, &bounds, nullptr))) {
        FillRect(dc, &bounds, GetSysColorBrush(fallback));
    }
}

RECT GroupHeader(int top) {
    return {12, top, SidebarWidth - 12, top + 24};
}

void DrawGroup(App& app, HDC dc, int top, int bottom) {
    const RECT header = GroupHeader(top);
    const RECT body = {header.left, header.bottom, header.right, bottom};
    const bool themedBody = app.shellTheme.body == CLR_INVALID && app.explorerTheme &&
        SUCCEEDED(DrawThemeBackground(app.explorerTheme, dc, EBP_NORMALGROUPBACKGROUND, 0, &body, nullptr));
    if (!themedBody) {
        FillRect(dc, &body, app.groupBrush ? app.groupBrush : GetSysColorBrush(COLOR_BTNFACE));
        FrameRect(dc, &body, GetSysColorBrush(COLOR_3DSHADOW));
    }
    if (!app.shellTheme.DrawHeading(dc, header)) {
        ThemeSurface(app.explorerTheme, dc, EBP_NORMALGROUPHEAD, header, COLOR_BTNFACE);
        if (!app.explorerTheme) FrameRect(dc, &header, GetSysColorBrush(COLOR_3DSHADOW));
    }
}

Gdiplus::Color PreviewTile(int baseColor, int tintColor, int tintPercent) {
    const COLORREF base = GetSysColor(baseColor);
    const COLORREF tint = GetSysColor(tintColor);
    const auto mix = [tintPercent](BYTE a, BYTE b) {
        return static_cast<BYTE>((a * (100 - tintPercent) + b * tintPercent) / 100);
    };
    return Gdiplus::Color(mix(GetRValue(base), GetRValue(tint)), mix(GetGValue(base), GetGValue(tint)),
                          mix(GetBValue(base), GetBValue(tint)));
}

COLORREF CompactStatusColor() {
    return Blend(GetSysColor(COLOR_BTNFACE), GetSysColor(COLOR_WINDOW), 58);
}

void DrawBackdrop(App& app, HDC dc, const RECT& client) {
    FillRect(dc, &client, GetSysColorBrush(app.options.advanced ? COLOR_WINDOW : COLOR_BTNFACE));

    const int toolbarHeight = app.options.advanced ? ToolbarHeight : CompactToolbarHeight;
    const RECT toolbar = {0, 0, client.right, toolbarHeight};
    const RECT divider = {0, toolbarHeight - 1, client.right, toolbarHeight};
    if (UseOfficeStyle(app)) {
        const COLORREF face = GetSysColor(COLOR_BTNFACE);
        Win32xx::CDC surface(dc);
        if (app.options.advanced) {
            DrawOfficeBand(surface, toolbar, app.sidebarStart);
        } else {
            surface.SolidFill(CompactStatusColor(), client);
            surface.GradientFill(Blend(face, GetSysColor(COLOR_WINDOW), 80),
                                 Blend(face, app.sidebarStart, 15), toolbar, TRUE);
        }
        surface.SolidFill(Blend(face, app.sidebarStart, app.options.advanced ? 55 : 30), divider);
        if (app.options.advanced) {
            const RECT separator = {ToolbarSeparatorX, 9, ToolbarSeparatorX + 1, toolbarHeight - 9};
            surface.SolidFill(Blend(face, app.sidebarStart, 48), separator);
        }
    } else {
        FillRect(dc, &toolbar, GetSysColorBrush(COLOR_BTNFACE));
        FillRect(dc, &divider, GetSysColorBrush(COLOR_3DSHADOW));
    }

    if (!app.options.advanced) return;

    const RECT sidebar = {0, ToolbarHeight, SidebarWidth, client.bottom};
    FillRect(dc, &sidebar, GetSysColorBrush(COLOR_BTNFACE));
    if (app.themed && !app.shellTheme.DrawSidebar(dc, sidebar) && (!app.explorerTheme ||
        FAILED(DrawThemeBackground(app.explorerTheme, dc, EBP_HEADERBACKGROUND, 0, &sidebar, nullptr)))) {
        Gdiplus::Graphics surface(dc);
        const Gdiplus::Rect area(sidebar.left, sidebar.top, SidebarWidth, sidebar.bottom - sidebar.top);
        const auto color = [](COLORREF value) {
            return Gdiplus::Color(GetRValue(value), GetGValue(value), GetBValue(value));
        };
        Gdiplus::LinearGradientBrush gradient(area, color(app.sidebarStart), color(app.sidebarEnd),
                                              Gdiplus::LinearGradientModeVertical);
        surface.FillRectangle(&gradient, area);
    }
    DrawGroup(app, dc, CaptureGroupTop, CaptureGroupBottom);
    DrawGroup(app, dc, AppearanceGroupTop, AppearanceGroupBottom);

    const RECT footer = {SidebarWidth, client.bottom - 39, client.right, client.bottom};
    FillRect(dc, &footer, GetSysColorBrush(COLOR_BTNFACE));
}

bool CopyBackdrop(App& app, HDC target, const RECT& client, const RECT& clip) {
    if (!app.backdrop || app.backdropSize.cx != client.right || app.backdropSize.cy != client.bottom) {
        DiscardBackdrop(app);
        app.backdrop = CreateCompatibleBitmap(target, client.right, client.bottom);
        if (!app.backdrop) return false;
    }
    const HDC memory = CreateCompatibleDC(target);
    if (!memory) return false;
    const HGDIOBJ original = SelectObject(memory, app.backdrop);
    bool copied = false;
    if (original) {
        if (!app.backdropSize.cx) {
            DrawBackdrop(app, memory, client);
            app.backdropSize = {client.right, client.bottom};
        }
        copied = BitBlt(target, clip.left, clip.top, clip.right - clip.left, clip.bottom - clip.top,
                       memory, clip.left, clip.top, SRCCOPY) != FALSE;
        SelectObject(memory, original);
    }
    DeleteDC(memory);
    return copied;
}

void DrawPreview(App& app, HDC dc, const RECT& client) {
    const COLORREF text = app.shellTheme.headingText != CLR_INVALID ? app.shellTheme.headingText :
                          PartColor(app.explorerTheme, EBP_NORMALGROUPHEAD, TMT_TEXTCOLOR, COLOR_BTNTEXT);
    const HFONT groupFont = app.groupHeadingFont ? app.groupHeadingFont : app.font;
    const HGDIOBJ oldFont = SelectObject(dc, groupFont);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, text);
    RECT capture = GroupHeader(CaptureGroupTop);
    RECT appearance = GroupHeader(AppearanceGroupTop);
    InflateRect(&capture, -12, 0);
    InflateRect(&appearance, -12, 0);
    constexpr UINT headingFormat = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
    DrawTextW(dc, Tr(L"Захват"), -1, &capture, headingFormat);
    DrawTextW(dc, Tr(L"Оформление"), -1, &appearance, headingFormat);
    SelectObject(dc, oldFont);
    Label(dc, app.headingFont, Tr(L"Предпросмотр"), SidebarWidth + 14, 59, GetSysColor(COLOR_WINDOWTEXT));
    RECT preview = {SidebarWidth + 14, 84, client.right - 14, client.bottom - 49};
    if (IsRectEmpty(&preview)) return;
    FrameRect(dc, &preview, GetSysColorBrush(COLOR_3DSHADOW));
    InflateRect(&preview, -1, -1);
    if (!app.image) {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        const HGDIOBJ oldFont = SelectObject(dc, app.font);
        DrawTextW(dc, Tr(L"Здесь появится снимок"), -1, &preview, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        SelectObject(dc, oldFont);
        return;
    }
    Gdiplus::Graphics graphics(dc);
    Gdiplus::HatchBrush checker(Gdiplus::HatchStyleLargeCheckerBoard,
                                PreviewTile(COLOR_WINDOW, COLOR_WINDOWTEXT, app.highContrast ? 35 : 16),
                                PreviewTile(COLOR_WINDOW, COLOR_WINDOWTEXT, 0));
    int width = preview.right - preview.left;
    int height = preview.bottom - preview.top;
    graphics.FillRectangle(&checker, static_cast<int>(preview.left), static_cast<int>(preview.top), width, height);
    const double scale = std::min({1.0, width / double(app.image->GetWidth()),
                                   height / double(app.image->GetHeight())});
    const int imageWidth = std::max(1, int(app.image->GetWidth() * scale));
    const int imageHeight = std::max(1, int(app.image->GetHeight() * scale));
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    const Gdiplus::Rect destination(static_cast<int>(preview.left) + (width - imageWidth) / 2,
                                    static_cast<int>(preview.top) + (height - imageHeight) / 2,
                                    imageWidth, imageHeight);
    graphics.DrawImage(app.image.get(), destination, 0, 0, app.image->GetWidth(), app.image->GetHeight(),
                       Gdiplus::UnitPixel);
}

void PaintBackgroundRegion(App& app, HDC dc, const RECT& client, const RECT& clip) {
    if (!CopyBackdrop(app, dc, client, clip)) FillRect(dc, &clip, GetSysColorBrush(app.options.advanced ? COLOR_WINDOW : COLOR_BTNFACE));
}

void PaintMainView(App& app, HDC target, const RECT& client, const RECT& clip) {
    if (IsRectEmpty(&clip)) return;
    const HDC memory = CreateCompatibleDC(target);
    const HBITMAP image = CreateCompatibleBitmap(target, client.right, client.bottom);
    const HGDIOBJ original = memory && image ? SelectObject(memory, image) : nullptr;
    if (original) {
        if (!CopyBackdrop(app, memory, client, client)) DrawBackdrop(app, memory, client);
        if (app.options.advanced) DrawPreview(app, memory, client);
        // The paint DC owns the update region and excludes child controls.
        BitBlt(target, clip.left, clip.top, clip.right - clip.left, clip.bottom - clip.top,
               memory, clip.left, clip.top, SRCCOPY);
        SelectObject(memory, original);
    } else {
        PaintBackgroundRegion(app, target, client, clip);
    }
    if (image) DeleteObject(image);
    if (memory) DeleteDC(memory);
}

void PaintCommand(App& app, const DRAWITEMSTRUCT& item) {
    const RECT bounds = item.rcItem;
    const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
    const HDC buffer = CreateCompatibleDC(item.hDC);
    const HBITMAP image = CreateCompatibleBitmap(item.hDC, width, height);
    const HGDIOBJ original = buffer && image ? SelectObject(buffer, image) : nullptr;
    const HDC dc = original ? buffer : item.hDC;
    const RECT button = original ? RECT{0, 0, width, height} : bounds;
    FillRect(dc, &button, GetSysColorBrush(COLOR_BTNFACE));
    if (original) {
        RECT client;
        GetClientRect(app.main, &client);
        POINT origin = {0, 0};
        MapWindowPoints(item.hwndItem, app.main, &origin, 1);
        const RECT region = {origin.x, origin.y, origin.x + width, origin.y + height};
        SetViewportOrgEx(dc, -origin.x, -origin.y, nullptr);
        CopyBackdrop(app, dc, client, region);
        SetViewportOrgEx(dc, 0, 0, nullptr);
    }

    const bool disabled = item.itemState & ODS_DISABLED;
    const bool pressed = item.itemState & ODS_SELECTED;
    const bool focused = item.itemState & ODS_FOCUS;
    const int state = disabled ? PBS_DISABLED : pressed ? PBS_PRESSED : (item.itemState & ODS_HOTLIGHT) ?
                      PBS_HOT : focused ? PBS_DEFAULTED : PBS_NORMAL;
    RECT textRect = button;
    const bool officeButton = original && UseOfficeStyle(app) && IsToolbarCommand(app.options.advanced, item.CtlID);
    const bool compactOffice = officeButton && !app.options.advanced;
    const bool highlighted = !disabled && (pressed || GetPropW(item.hwndItem, CommandHover));
    if (officeButton && (highlighted || compactOffice)) {
        Win32xx::CDC surface(dc);
        RECT inside = button;
        InflateRect(&inside, -1, -1);
        const COLORREF face = GetSysColor(COLOR_BTNFACE);
        surface.SolidFill(Blend(face, app.sidebarStart, highlighted ? 75 : 32), button);
        if (highlighted) {
            surface.GradientFill(pressed ? RGB(255, 207, 123) : RGB(255, 247, 215),
                                 RGB(255, 222, 155), inside, TRUE);
        } else {
            surface.GradientFill(GetSysColor(COLOR_WINDOW), Blend(face, app.sidebarStart, 9), inside, TRUE);
        }
    }
    const bool themedButton = !officeButton && app.buttonTheme &&
        SUCCEEDED(DrawThemeBackground(app.buttonTheme, dc, BP_PUSHBUTTON, state, &button, nullptr));
    if (!officeButton && !themedButton) {
        RECT border = button;
        DrawFrameControl(dc, &border, DFC_BUTTON, DFCS_BUTTONPUSH | (disabled ? DFCS_INACTIVE : 0) |
                        (pressed ? DFCS_PUSHED : 0));
        if (pressed) OffsetRect(&textRect, 1, 1);
    }
    InflateRect(&textRect, officeButton ? -4 : -5, -2);
    wchar_t text[64];
    GetWindowTextW(item.hwndItem, text, ARRAYSIZE(text));
    const HGDIOBJ oldFont = SelectObject(dc, app.font);
    SIZE labelSize = {};
    if (compactOffice) GetTextExtentPoint32W(dc, text, lstrlenW(text), &labelSize);
    bool hasIcon = false;
    if (item.CtlID == More && app.menuArrow) {
        int arrowWidth, arrowHeight;
        if (ImageList_GetIconSize(app.menuArrow, &arrowWidth, &arrowHeight)) {
            if (compactOffice) {
                const LONG contentWidth = std::min(textRect.right - textRect.left,
                                                   labelSize.cx + arrowWidth + 4);
                const LONG center = (textRect.left + textRect.right) / 2;
                textRect.left = center - contentWidth / 2;
                textRect.right = textRect.left + contentWidth;
            }
            ImageList_Draw(app.menuArrow, 0, dc, textRect.right - arrowWidth - (compactOffice ? 0 : 3),
                           button.top + (height - arrowHeight) / 2, ILD_TRANSPARENT);
            textRect.right -= arrowWidth + 4;
        }
    }
    for (size_t i = 0; i < ARRAYSIZE(app.buttonImages); ++i) {
        if (CommandButtons[i] != static_cast<int>(item.CtlID) || !app.buttonImages[i]) continue;
        int iconWidth, iconHeight;
        if (ImageList_GetIconSize(app.buttonImages[i], &iconWidth, &iconHeight)) {
            if (compactOffice) {
                const LONG leftover = textRect.right - textRect.left - iconWidth - 4 - labelSize.cx;
                textRect.left += std::max(0L, leftover / 2);
            }
            ImageList_Draw(app.buttonImages[i], 0, dc, textRect.left,
                           button.top + (height - iconHeight) / 2,
                           disabled ? ILD_BLEND50 : ILD_TRANSPARENT);
            textRect.left += iconWidth + 4;
            hasIcon = true;
        }
        break;
    }
    SetBkMode(dc, TRANSPARENT);
    const DWORD format = (officeButton && hasIcon ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    if (!themedButton || FAILED(DrawThemeText(app.buttonTheme, dc, BP_PUSHBUTTON, state,
                                              text, -1, format, 0, &textRect))) {
        SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
        DrawTextW(dc, text, -1, &textRect, format);
    }
    if (focused && !(item.itemState & ODS_NOFOCUSRECT)) {
        RECT focus = button;
        InflateRect(&focus, -4, -4);
        DrawFocusRect(dc, &focus);
    }
    SelectObject(dc, oldFont);
    if (original) {
        BitBlt(item.hDC, bounds.left, bounds.top, width, height, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, original);
    }
    if (image) DeleteObject(image);
    if (buffer) DeleteDC(buffer);
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    App* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<App*>(create->lpCreateParams);
        app->main = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    if (!app) return DefWindowProcW(hwnd, message, wParam, lParam);
    if (app->taskbarCreated && message == app->taskbarCreated) {
        app->trayVisible = false;
        ClearNotification(*app);
        if (!app->pending) EnsureTray(*app);
        return 0;
    }
    switch (message) {
    case WM_COMMAND:
        if (LOWORD(wParam) == Delay && HIWORD(wParam) == EN_CHANGE) {
            app->options.delay = Number(*app, Delay, 30);
            SyncQuickDelay(*app);
            return 0;
        }
        if (LOWORD(wParam) == QuickDelay && HIWORD(wParam) == CBN_SELCHANGE) {
            const LRESULT item = SendDlgItemMessageW(hwnd, QuickDelay, CB_GETCURSEL, 0, 0);
            if (item == 5) { OpenSettings(*app); SyncQuickDelay(*app); }
            else if (item >= 0 && item < 5) {
                SetDlgItemInt(hwnd, Delay, item == 4 ? 5 : static_cast<UINT>(item), FALSE);
                SaveOptions(app->options);
            }
            return 0;
        }
        if ((LOWORD(wParam) == Mode && HIWORD(wParam) == CBN_SELCHANGE) ||
            (LOWORD(wParam) == Targets && HIWORD(wParam) == LBN_SELCHANGE)) {
            UpdateMode(*app);
            return 0;
        }
        if (LOWORD(wParam) == Targets && HIWORD(wParam) == LBN_DBLCLK) {
            BeginSelection(*app);
            return 0;
        }
        if (HIWORD(wParam) == BN_CLICKED) {
            switch (LOWORD(wParam)) {
            case Pick: BeginSelection(*app); return 0;
            case RestoreProgram: ShowMain(*app); return 0;
            case ExitProgram: DestroyWindow(hwnd); return 0;
            case More: ShowMoreMenu(*app); return 0;
            case OpenFolder: {
                wchar_t directory[MAX_PATH];
                if (CaptureFolder(*app, directory)) OpenDirectory(*app, directory);
                else StatusText(*app, Tr(L"Папка со снимками недоступна."));
                return 0;
            }
            case Pointer: app->options.pointer = Checked(*app, Pointer); SaveOptions(app->options); return 0;
            case SwitchView:
                app->options.advanced = !app->options.advanced;
                ApplyView(*app);
                SaveOptions(app->options);
                return 0;
            case Settings: OpenSettings(*app); return 0;
            case Reload: ReloadWindows(*app); return 0;
            case Transparent:
            case Shadow: RefreshImage(*app); return 0;
            case Background: ChooseBackground(*app); return 0;
            case Save: if (app->image) ExportPng(*app); return 0;
            case Copy:
                if (app->image) StatusText(*app, CopyImage(hwnd, *app->image)
                                          ? Tr(L"Снимок скопирован.") : Tr(L"Не удалось открыть буфер обмена."));
                return 0;

            }
        }
        if (LOWORD(wParam) == Padding && HIWORD(wParam) == EN_CHANGE && app->source) RefreshImage(*app);
        break;
    case WM_HOTKEY:
        if (wParam == CaptureHotkey) {
            HWND active = GetForegroundWindow();
            if (IsCaptureWindow(*app, active)) BeginSelection(*app, active);
            else if (!app->pending) BeginSelection(*app);
        }
        return 0;
    case ShowMainMessage:
        ShowMain(*app);
        return 0;
    case WM_CLOSE:
        if (!app->options.closeToTray) DestroyWindow(hwnd);
        else {
            EnsureTray(*app);
            ShowWindow(hwnd, SW_HIDE);
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == ExitSystemMenu) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_ENDSESSION:
        if (wParam) DestroyWindow(hwnd);
        return 0;
    case TrayMessage:
        if (wParam != TrayIconId || !app->trayVisible) return 0;
        if (lParam == NIN_BALLOONUSERCLICK && app->notificationActive) {
            ClearNotification(*app);
            OpenDirectory(*app, app->notificationFolder);
        } else if (lParam == NIN_BALLOONHIDE || lParam == NIN_BALLOONTIMEOUT) {
            ClearNotification(*app);
        } else if (lParam == WM_LBUTTONUP) {
            ShowMain(*app);
        } else if (lParam == WM_RBUTTONUP) {
            ShowTrayMenu(*app);
        }
        return 0;
    case WM_TIMER:
        if (wParam == CaptureTimer) FinishCapture(*app);
        if (wParam == TrayTimer) ClearNotification(*app);
        if (wParam == TrayRetryTimer) EnsureTray(*app);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) != WA_INACTIVE && !app->pending && GetDlgItem(hwnd, Targets)) {
            ReloadWindows(*app);
        }
        break;
    case WM_SIZE: {
        RECT client;
        GetClientRect(hwnd, &client);
        Layout(*app, client);
        return 0;
    }
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
        ResetViewTheme(*app);
        return DefWindowProcW(hwnd, message, wParam, lParam);
    case WM_DRAWITEM: {
        const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
        if (PaintCustomView(*app) && item && item->CtlType == ODT_BUTTON) {
            PaintCommand(*app, *item);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSTATIC:
        if (!app->options.advanced && UseOfficeStyle(*app) &&
            GetDlgCtrlID(reinterpret_cast<HWND>(lParam)) == Status) {
            const HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, CompactStatusColor());
            SetDCBrushColor(dc, CompactStatusColor());
            return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        }
        if (app->options.advanced) {
            const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            if (id == Instructions || id == DelayLabel || id == PaddingLabel ||
                id == Pointer || id == VisiblePixels || id == Transparent || id == Shadow) {
                const HDC dc = reinterpret_cast<HDC>(wParam);
                SetBkColor(dc, app->groupColor);
                SetTextColor(dc, PartColor(app->explorerTheme, EBP_NORMALGROUPBACKGROUND,
                                           TMT_TEXTCOLOR, COLOR_BTNTEXT));
                return reinterpret_cast<LRESULT>(app->groupBrush ? app->groupBrush : GetSysColorBrush(COLOR_BTNFACE));
            }
        }
        break;
    case WM_PRINTCLIENT:
        if (PaintCustomView(*app)) {
            const HDC dc = reinterpret_cast<HDC>(wParam);
            RECT client, clip;
            GetClientRect(hwnd, &client);
            if (GetClipBox(dc, &clip) > NULLREGION && IntersectRect(&clip, &clip, &client)) {
                if (lParam & PRF_CHILDREN) {
                    PaintMainView(*app, dc, client, clip);
                } else {
                    PaintBackgroundRegion(*app, dc, client, clip);
                }
            }
            return TRUE;
        }
        break;
    case WM_ERASEBKGND:
        // The buffered paint supplies the entire exposed area in one pass.
        if (PaintCustomView(*app)) return TRUE;
        break;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd, &paint);
        RECT client;
        GetClientRect(hwnd, &client);
        if (PaintCustomView(*app)) PaintMainView(*app, dc, client, paint.rcPaint);
        EndPaint(hwnd, &paint);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        info->ptMinTrackSize = app->options.advanced ? POINT{650, AdvancedMinHeight} : POINT{CompactWidth, CompactHeight};
        if (!app->options.advanced) info->ptMaxTrackSize.y = CompactHeight;
        return 0;
    }
    case WM_DESTROY:
        DiscardBackdrop(*app);
        if (app->groupBrush) DeleteObject(app->groupBrush);
        app->groupBrush = nullptr;
        if (app->explorerTheme) CloseThemeData(app->explorerTheme);
        if (app->buttonTheme) CloseThemeData(app->buttonTheme);
        app->buttonTheme = nullptr;
        app->explorerTheme = nullptr;
        HideTray(*app);
        RestoreWindow(*app);
        SaveOptions(app->options);
        UnregisterHotKey(hwnd, CaptureHotkey);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

bool Register(HINSTANCE instance, const wchar_t* name, WNDPROC proc, HBRUSH brush, HCURSOR cursor, HICON icon) {
    WNDCLASSEXW cls = {};
    cls.cbSize = sizeof(cls);
    cls.style = CS_HREDRAW | CS_VREDRAW;
    cls.lpfnWndProc = proc;
    cls.hInstance = instance;
    cls.lpszClassName = name;
    cls.hbrBackground = brush;
    cls.hCursor = cursor;
    cls.hIcon = icon;
    return RegisterClassExW(&cls) != 0;
}

int Run(HINSTANCE instance, int show, bool background) {
    App app = {};
    app.instance = instance;
    app.options = LoadOptions();
    SetInterfaceLanguage(app.options.language);
    app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    app.icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_SNAPXP), IMAGE_ICON,
                                            GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    app.smallIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_SNAPXP), IMAGE_ICON,
                                                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    app.folderIcon = ShellIcon(4, true);
    app.copyIcon = ShellIcon(1, true);
    app.settingsIcon = ShellIcon(21, true);
    app.captureIcon = ShellIcon(0, true);
    HBRUSH blue = CreateSolidBrush(RGB(0, 110, 220));
    int result = 1;
    if (Register(instance, MainClass, MainProc, GetSysColorBrush(COLOR_BTNFACE),
                 LoadCursorW(nullptr, IDC_ARROW), app.icon) &&
        Register(instance, PickerClass, PickerProc, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)),
                 LoadCursorW(nullptr, IDC_CROSS), nullptr) &&
        Register(instance, OutlineClass, DefWindowProcW, blue, nullptr, nullptr)) {
        app.main = CreateWindowExW(WS_EX_CONTROLPARENT, MainClass, L"SnapXP", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                   CW_USEDEFAULT, CW_USEDEFAULT, 760, AdvancedHeight, nullptr, nullptr, instance, &app);
        if (app.main) {
            SetWindowTextW(app.main, L"SnapXP");
            if (HMENU system = GetSystemMenu(app.main, FALSE)) {
                InsertMenuW(system, SC_CLOSE, MF_BYCOMMAND | MF_SEPARATOR, 0, nullptr);
                InsertMenuW(system, SC_CLOSE, MF_BYCOMMAND | MF_STRING, ExitSystemMenu, Tr(L"Выйти из SnapXP"));
            }
            SendMessageW(app.main, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(app.icon));
            SendMessageW(app.main, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(app.smallIcon));
            app.picker = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, PickerClass, L"SnapXP Capture",
                                         WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, &app);
            app.outline = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                          OutlineClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
        }
        if (app.main && app.picker && app.outline &&
            SetLayeredWindowAttributes(app.picker, 0, 1, LWA_ALPHA) &&
            SetLayeredWindowAttributes(app.outline, 0, 255, LWA_ALPHA)) {
            app.font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
            app.selectionHint = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                               L"STATIC", nullptr,
                                               WS_POPUP | WS_BORDER | SS_CENTER | SS_CENTERIMAGE,
                                               0, 0, 0, 0, app.picker, nullptr, instance, nullptr);
            if (app.selectionHint) {
                SendMessageW(app.selectionHint, WM_SETFONT, reinterpret_cast<WPARAM>(app.font), FALSE);
            }
            app.headingFont = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                           0, 0, DEFAULT_QUALITY, DEFAULT_PITCH, L"Tahoma");
            app.groupHeadingFont = CreateFontW(-12, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                                0, 0, DEFAULT_QUALITY, DEFAULT_PITCH, L"Tahoma");
            AddControls(app);
            ApplyOptions(app);
            ApplyView(app);
            ResetViewTheme(app);
            if (!RegisterCaptureKey(app.main, CaptureHotkey, app.options.hotkey)) {
                StatusText(app, Tr(L"Горячая клавиша занята. Используйте кнопку захвата."));
            }
            EnsureTray(app);
            if (!background) ShowWindow(app.main, show == SW_HIDE ? SW_SHOWNORMAL : show);
            MSG message;
            BOOL received;
            while ((received = GetMessageW(&message, nullptr, 0, 0)) > 0) {
                if (message.hwnd == app.picker || !IsDialogMessageW(app.main, &message)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
            result = received == 0 ? static_cast<int>(message.wParam) : 1;
        }
    }
    if (IsWindow(app.main)) DestroyWindow(app.main);
    if (app.selectionHint) DestroyWindow(app.selectionHint);
    if (app.outline) DestroyWindow(app.outline);
    if (app.picker) DestroyWindow(app.picker);
    UnregisterClassW(OutlineClass, instance);
    UnregisterClassW(PickerClass, instance);
    UnregisterClassW(MainClass, instance);
    DeleteObject(blue);
    if (app.headingFont) DeleteObject(app.headingFont);
    if (app.groupHeadingFont) DeleteObject(app.groupHeadingFont);
    if (app.menuArrow) ImageList_Destroy(app.menuArrow);
    for (HIMAGELIST images : app.buttonImages) {
        if (images) ImageList_Destroy(images);
    }
    for (HICON icon : {app.icon, app.smallIcon, app.folderIcon, app.copyIcon, app.settingsIcon, app.captureIcon}) {
        if (icon) DestroyIcon(icon);
    }
    return result;
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int show) {
    const bool background = !lstrcmpiW(command, L"--background");
    const HANDLE singleInstance = CreateMutexW(nullptr, FALSE, L"Local\\SnapXP");
    if (singleInstance && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (!background) {
            for (int attempt = 0; attempt < 20; ++attempt) {
                if (HWND previous = FindWindowW(MainClass, nullptr)) {
                    PostMessageW(previous, ShowMainMessage, 0, 0);
                    break;
                }
                Sleep(25);
            }
        }
        CloseHandle(singleInstance);
        return 0;
    }
    const INITCOMMONCONTROLSEX controls = {sizeof(controls), ICC_WIN95_CLASSES | ICC_HOTKEY_CLASS};
    InitCommonControlsEx(&controls);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        if (SUCCEEDED(com)) CoUninitialize();
        if (singleInstance) CloseHandle(singleInstance);
        return 1;
    }
    int result;
    {
        Win32xx::CWinApp framework;
        result = Run(instance, show, background);
    }
    if (singleInstance) CloseHandle(singleInstance);
    Gdiplus::GdiplusShutdown(token);
    if (SUCCEEDED(com)) CoUninitialize();
    if (result) MessageBoxW(nullptr, Tr(L"Не удалось запустить SnapXP."), L"SnapXP", MB_OK | MB_ICONERROR);
    return result;
}
