#include "office_style.h"

#include "options.h"
#include "resource.h"

#include <algorithm>
#include <cstddef>
#include <cwchar>
#include <shlobj.h>
#include <shellapi.h>
#include <uxtheme.h>

namespace {
constexpr wchar_t RegistryPath[] = L"Software\\SnapXP";
constexpr wchar_t SettingsValue[] = L"Settings031";
constexpr wchar_t PreviousSettingsValue[] = L"Settings030";

constexpr wchar_t RunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t RunValue[] = L"SnapXP";

bool StartupEnabled() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    const bool present = RegQueryValueExW(key, RunValue, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(key);
    return present;
}

bool SetStartup(bool enabled) {
    wchar_t command[MAX_PATH + 20];
    if (enabled) {
        wchar_t executable[MAX_PATH];
        const DWORD length = GetModuleFileNameW(nullptr, executable, ARRAYSIZE(executable));
        if (!length || length >= ARRAYSIZE(executable) ||
            swprintf(command, ARRAYSIZE(command), L"\"%ls\" --background", executable) < 0 ||
            lstrlenW(command) >= 260) return false;
    }
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RunKey, 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    const LONG result = enabled ?
        RegSetValueExW(key, RunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(command),
                       (lstrlenW(command) + 1) * sizeof(wchar_t)) :
        RegDeleteValueW(key, RunValue);
    RegCloseKey(key);
    return result == ERROR_SUCCESS || (!enabled && result == ERROR_FILE_NOT_FOUND);
}

struct DialogState {
    Options options;
    HWND owner;
    int hotkeyId;
    HICON appIcon;
    bool officePreview;
};

bool IsDirectory(const wchar_t* path) {
    const DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

void SetOptionCheck(HWND dialog, int id, bool enabled) {
    CheckDlgButton(dialog, id, enabled ? BST_CHECKED : BST_UNCHECKED);
}

bool OptionChecked(HWND dialog, int id) {
    return IsDlgButtonChecked(dialog, id) == BST_CHECKED;
}

enum Page { OutputPage, CapturePage, AppearancePage, ProgramPage };

struct SettingsPage {
    const wchar_t* name;
    int controls[12];
};

const SettingsPage Pages[] = {
    {L"Сохранение", {IDC_OUTPUT_LABEL, IDC_OUTPUT, IDC_FOLDER, IDC_BROWSE, IDC_VARIANTS,
                    IDC_FRAME_FIRST, IDC_FRAME_FIRST + 1, IDC_FRAME_FIRST + 2,
                    IDC_FRAME_FIRST + 3, IDC_FRAME_FIRST + 4, IDC_COPY_AFTER_CAPTURE}},
    {L"Захват", {IDC_WINDOW_SIZE_LABEL, IDC_WIDTH, IDC_WINDOW_SIZE_BY, IDC_HEIGHT,
                IDC_WINDOW_SIZE_HINT, IDC_DELAY_LABEL, IDC_DELAY, IDC_HOTKEY_LABEL, IDC_HOTKEY,
                IDC_POINTER, IDC_CLEARTYPE, IDC_NATIVE_SHADOW}},
    {L"Оформление", {IDC_CANVAS_LABEL, IDC_CANVAS_WIDTH, IDC_CANVAS_BY, IDC_CANVAS_HEIGHT,
                     IDC_CROP, IDC_CENTER, IDC_FRAME_LABEL, IDC_TITLE_STATE}},
    {L"Программа", {IDC_LANGUAGE_LABEL, IDC_LANGUAGE, IDC_STARTUP, IDC_CLOSE_TO_TRAY, IDC_OFFICE_STYLE, IDC_ABOUT}}
};

void ShowPage(HWND dialog, int page) {
    if (page < 0 || page >= static_cast<int>(ARRAYSIZE(Pages))) return;
    for (const auto& section : Pages) {
        for (int id : section.controls) {
            if (id) ShowWindow(GetDlgItem(dialog, id), SW_HIDE);
        }
    }
    for (int id : Pages[page].controls) {
        if (id) ShowWindow(GetDlgItem(dialog, id), SW_SHOW);
    }
    SetDlgItemTextW(dialog, IDC_PAGE_TITLE, Tr(Pages[page].name));
    SendDlgItemMessageW(dialog, IDC_CATEGORY, LB_SETCURSEL, page, 0);
}

void UpdateOutputControls(HWND dialog) {
    const bool disk = SendDlgItemMessageW(dialog, IDC_OUTPUT, CB_GETCURSEL, 0, 0) == DiskOutput;
    EnableWindow(GetDlgItem(dialog, IDC_COPY_AFTER_CAPTURE),
                 SendDlgItemMessageW(dialog, IDC_OUTPUT, CB_GETCURSEL, 0, 0) != ClipboardOutput);
    EnableWindow(GetDlgItem(dialog, IDC_FOLDER), disk);
    EnableWindow(GetDlgItem(dialog, IDC_BROWSE), disk);
    for (int i = 0; i <= MaskFrame; ++i) EnableWindow(GetDlgItem(dialog, IDC_FRAME_FIRST + i), disk);
}

void BrowseFolder(HWND dialog) {
    BROWSEINFOW browse = {};
    browse.hwndOwner = dialog;
    browse.lpszTitle = Tr(L"Куда сохранять PNG?");
    browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE folder = SHBrowseForFolderW(&browse);
    if (!folder) return;
    wchar_t path[MAX_PATH];
    if (SHGetPathFromIDListW(folder, path)) SetDlgItemTextW(dialog, IDC_FOLDER, path);
    CoTaskMemFree(folder);
}

bool Apply(HWND dialog, DialogState& state) {
    Options next = state.options;
    next.output = static_cast<UINT>(SendDlgItemMessageW(dialog, IDC_OUTPUT, CB_GETCURSEL, 0, 0));
    GetDlgItemTextW(dialog, IDC_FOLDER, next.folder, ARRAYSIZE(next.folder));
    next.width = GetDlgItemInt(dialog, IDC_WIDTH, nullptr, FALSE);
    next.height = GetDlgItemInt(dialog, IDC_HEIGHT, nullptr, FALSE);
    next.canvasWidth = GetDlgItemInt(dialog, IDC_CANVAS_WIDTH, nullptr, FALSE);
    next.canvasHeight = GetDlgItemInt(dialog, IDC_CANVAS_HEIGHT, nullptr, FALSE);
    next.delay = GetDlgItemInt(dialog, IDC_DELAY, nullptr, FALSE);
    next.pointer = OptionChecked(dialog, IDC_POINTER);
    next.copyAfterCapture = OptionChecked(dialog, IDC_COPY_AFTER_CAPTURE);
    next.officeStyle = OptionChecked(dialog, IDC_OFFICE_STYLE);
    next.closeToTray = OptionChecked(dialog, IDC_CLOSE_TO_TRAY);
    next.language = SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_GETCURSEL, 0, 0) == 1
        ? Language::English : Language::Russian;
    next.standardSmoothing = OptionChecked(dialog, IDC_CLEARTYPE);
    next.noSystemShadow = OptionChecked(dialog, IDC_NATIVE_SHADOW);
    next.centered = OptionChecked(dialog, IDC_CENTER);
    next.hotkey = static_cast<UINT>(SendDlgItemMessageW(dialog, IDC_HOTKEY, HKM_GETHOTKEY, 0, 0));
    next.titleState = static_cast<UINT>(SendDlgItemMessageW(dialog, IDC_TITLE_STATE, CB_GETCURSEL, 0, 0));
    next.frames = 0;
    for (int i = 0; i <= MaskFrame; ++i) {
        if (OptionChecked(dialog, IDC_FRAME_FIRST + i)) next.frames |= 1u << i;
    }
    const wchar_t* error = nullptr;
    int errorPage = OutputPage;
    wchar_t defaultFolder[MAX_PATH];
    if (DocumentsFolder(defaultFolder, false) && !lstrcmpiW(next.folder, defaultFolder)) next.folder[0] = L'\0';
    if (next.output == DiskOutput && next.folder[0] && !IsDirectory(next.folder)) {
        error = Tr(L"Выберите существующую папку или оставьте поле пустым для «Мои документы\\SnapXP».");
    }
    else if (next.output == DiskOutput && !next.frames) error = Tr(L"Отметьте хотя бы один вариант PNG.");
    else if (!!next.width != !!next.height || next.width > 8192 || next.height > 8192) {
        error = Tr(L"Укажите обе стороны размером до 8192 пикселей. Для исходного размера окна введите 0 × 0.");
        errorPage = CapturePage;
    } else if (next.canvasWidth > 8192 || next.canvasHeight > 8192 ||
               (next.centered && (!next.canvasWidth || !next.canvasHeight))) {
        error = Tr(L"Укажите обе стороны холста размером до 8192 пикселей.");
        errorPage = AppearancePage;
    } else if (next.delay > 30) {
        error = Tr(L"Задержка должна быть от 0 до 30 секунд.");
        errorPage = CapturePage;
    }
    if (!error && next.hotkey != state.options.hotkey) {
        UnregisterHotKey(state.owner, state.hotkeyId);
        if (!RegisterCaptureKey(state.owner, state.hotkeyId, next.hotkey)) {
            RegisterCaptureKey(state.owner, state.hotkeyId, state.options.hotkey);
            error = Tr(L"Сочетание занято или недоступно.");
            errorPage = CapturePage;
        }
    }
    const bool startup = OptionChecked(dialog, IDC_STARTUP);
    if (!error && (startup || StartupEnabled()) && !SetStartup(startup)) {
        if (next.hotkey != state.options.hotkey) {
            UnregisterHotKey(state.owner, state.hotkeyId);
            RegisterCaptureKey(state.owner, state.hotkeyId, state.options.hotkey);
        }
        error = Tr(L"Не удалось изменить запуск SnapXP вместе с Windows.");
        errorPage = ProgramPage;
    }
    if (error) {
        ShowPage(dialog, errorPage);
        MessageBoxW(dialog, error, Tr(L"Настройки SnapXP"), MB_OK | MB_ICONWARNING);
        return false;
    }
    state.options = next;
    return true;
}

INT_PTR CALLBACK OptionsProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        auto* state = reinterpret_cast<DialogState*>(lParam);
        SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));
        const auto& options = state->options;
        SetWindowTextW(dialog, Tr(L"Настройки SnapXP"));
        TranslateWindowLabels(dialog);
        for (const wchar_t* label : {L"Русский", L"English"}) {
            SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        }
        SendDlgItemMessageW(dialog, IDC_LANGUAGE, CB_SETCURSEL, static_cast<WPARAM>(options.language), 0);
        for (const wchar_t* label : {Tr(L"Только предпросмотр"), Tr(L"Сохранить PNG на диск"), Tr(L"Копировать в буфер")}) {
            SendDlgItemMessageW(dialog, IDC_OUTPUT, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        }
        SendDlgItemMessageW(dialog, IDC_OUTPUT, CB_SETCURSEL, options.output, 0);
        for (const wchar_t* label : {Tr(L"Текущая"), Tr(L"Как у активного окна"), Tr(L"Как у неактивного окна")}) {
            SendDlgItemMessageW(dialog, IDC_TITLE_STATE, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
        }
        SendDlgItemMessageW(dialog, IDC_TITLE_STATE, CB_SETCURSEL, options.titleState, 0);
        wchar_t defaultFolder[MAX_PATH];
        const wchar_t* folder = options.folder;
        if (!folder[0] && DocumentsFolder(defaultFolder, false)) folder = defaultFolder;
        SetDlgItemTextW(dialog, IDC_FOLDER, folder);
        SendDlgItemMessageW(dialog, IDC_FOLDER, EM_SETLIMITTEXT, MAX_PATH - 1, 0);
        const int fields[] = {IDC_WIDTH, IDC_HEIGHT, IDC_CANVAS_WIDTH, IDC_CANVAS_HEIGHT, IDC_DELAY};
        const UINT values[] = {options.width, options.height, options.canvasWidth, options.canvasHeight, options.delay};
        for (int i = 0; i < 5; ++i) {
            SendDlgItemMessageW(dialog, fields[i], EM_SETLIMITTEXT, i == 4 ? 2 : 4, 0);
            SetDlgItemInt(dialog, fields[i], values[i], FALSE);
        }
        SetOptionCheck(dialog, IDC_POINTER, options.pointer);
        SetOptionCheck(dialog, IDC_COPY_AFTER_CAPTURE, options.copyAfterCapture);
        SetOptionCheck(dialog, IDC_OFFICE_STYLE, options.officeStyle);
        SetOptionCheck(dialog, IDC_CLOSE_TO_TRAY, options.closeToTray);
        SetOptionCheck(dialog, IDC_STARTUP, StartupEnabled());
        SetOptionCheck(dialog, IDC_CLEARTYPE, options.standardSmoothing);
        SetOptionCheck(dialog, IDC_NATIVE_SHADOW, options.noSystemShadow);
        CheckRadioButton(dialog, IDC_CROP, IDC_CENTER, options.centered ? IDC_CENTER : IDC_CROP);
        SendDlgItemMessageW(dialog, IDC_HOTKEY, HKM_SETHOTKEY, options.hotkey, 0);
        for (int i = 0; i <= MaskFrame; ++i) SetOptionCheck(dialog, IDC_FRAME_FIRST + i, options.frames & (1u << i));
        UpdateOutputControls(dialog);
        for (const auto& page : Pages) {
            SendDlgItemMessageW(dialog, IDC_CATEGORY, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Tr(page.name)));
        }
        ShowPage(dialog, OutputPage);
        return TRUE;
    }
    auto* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (state && state->officePreview) {
        const COLORREF accent = GetSysColor(COLOR_ACTIVECAPTION);
        const COLORREF face = GetSysColor(COLOR_BTNFACE);
        const COLORREF background = Blend(face, GetSysColor(COLOR_WINDOW), 76);
        if (message == WM_ERASEBKGND) {
            RECT client;
            GetClientRect(dialog, &client);
            RECT units = {7, 0, 7, 130};
            MapDialogRect(dialog, &units);
            Win32xx::CDC surface(reinterpret_cast<HDC>(wParam));
            surface.SolidFill(background, client);
            const RECT border = {units.left, units.bottom, client.right - units.right, units.bottom + 1};
            surface.SolidFill(Blend(face, accent, 25), border);
            return TRUE;
        }
        if (message == WM_CTLCOLORSTATIC || message == WM_CTLCOLORBTN) {
            const HDC dc = reinterpret_cast<HDC>(wParam);
            SetBkColor(dc, background);
            SetDCBrushColor(dc, background);
            return reinterpret_cast<INT_PTR>(GetStockObject(DC_BRUSH));
        }
    }
    const bool officeClicked = message == WM_COMMAND && LOWORD(wParam) == IDC_OFFICE_STYLE;
    if (state && (officeClicked || message == WM_THEMECHANGED ||
                  message == WM_SYSCOLORCHANGE || message == WM_SETTINGCHANGE)) {
        state->officePreview = OptionChecked(dialog, IDC_OFFICE_STYLE) &&
                               IsThemeActive() && !HighContrastEnabled();
        RedrawWindow(dialog, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
        if (officeClicked) return TRUE;
    }
    if (message == WM_COMMAND) {
        switch (LOWORD(wParam)) {
        case IDC_CATEGORY:
            if (HIWORD(wParam) == LBN_SELCHANGE) {
                ShowPage(dialog, static_cast<int>(SendDlgItemMessageW(dialog, IDC_CATEGORY, LB_GETCURSEL, 0, 0)));
            }
            return TRUE;
        case IDC_OUTPUT:
            if (HIWORD(wParam) == CBN_SELCHANGE) UpdateOutputControls(dialog);
            return TRUE;
        case IDC_ABOUT: {
            const auto* state = reinterpret_cast<const DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
            // Older ShellAbout implementations can modify their input strings.
            wchar_t name[] = L"SnapXP 1.1.3";
            wchar_t description[192];
            lstrcpynW(description, Tr(L"Автор идеи - Даниэль Мысливец\nСоздание снимков разных частей экрана"),
                      ARRAYSIZE(description));
            ShellAboutW(dialog, name, description, state->appIcon);
            return TRUE;
        }
        case IDC_BROWSE: BrowseFolder(dialog); return TRUE;
        case IDOK: {
            auto* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
            if (Apply(dialog, *state)) EndDialog(dialog, IDOK);
            return TRUE;
        }
        case IDCANCEL: EndDialog(dialog, IDCANCEL); return TRUE;
        }
    }
    return FALSE;
}
}

bool RegisterCaptureKey(HWND owner, int id, UINT key) {
    if (!LOBYTE(key)) return true;
    const UINT flags = HIBYTE(key);
    UINT modifiers = 0;
    if (flags & HOTKEYF_CONTROL) modifiers |= MOD_CONTROL;
    if (flags & HOTKEYF_SHIFT) modifiers |= MOD_SHIFT;
    if (flags & HOTKEYF_ALT) modifiers |= MOD_ALT;
    return RegisterHotKey(owner, id, modifiers, LOBYTE(key)) != FALSE;
}

bool EditOptions(HWND owner, HINSTANCE instance, Options& options, int hotkeyId, HICON appIcon) {
    DialogState state = {options, owner, hotkeyId, appIcon,
                         options.officeStyle && IsThemeActive() && !HighContrastEnabled()};
    if (DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_OPTIONS), owner, OptionsProc,
                        reinterpret_cast<LPARAM>(&state)) != IDOK) return false;
    options = state.options;
    return true;
}

Options LoadOptions() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RegistryPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return {};
    Options options;
    DWORD size = sizeof(options), type = 0;
    LONG read = RegQueryValueExW(key, SettingsValue, nullptr, &type,
                                 reinterpret_cast<BYTE*>(&options), &size);
    const bool migrate = read == ERROR_FILE_NOT_FOUND;
    if (migrate) {
        size = sizeof(options);
        read = RegQueryValueExW(key, PreviousSettingsValue, nullptr, &type,
                                reinterpret_cast<BYTE*>(&options), &size);
    }
    RegCloseKey(key);
    if (size == offsetof(Options, closeToTray)) options.closeToTray = TRUE;
    if (size <= offsetof(Options, language)) options.language = Language::Russian;
    if (read != ERROR_SUCCESS || (size != sizeof(options) && size != offsetof(Options, closeToTray) &&
        size != offsetof(Options, language) && size != offsetof(Options, officeStyle) &&
        size != offsetof(Options, copyAfterCapture)) ||
        type != REG_BINARY ||
        options.output > ClipboardOutput || options.titleState > 2 || options.width > 8192 || options.height > 8192 ||
        options.canvasWidth > 8192 || options.canvasHeight > 8192 || options.delay > 30) return {};
    options.folder[MAX_PATH - 1] = L'\0';
    if (options.language != Language::English) options.language = Language::Russian;
    if (migrate && options.output == ManualOutput) {
        options.output = DiskOutput;
        options.folder[0] = L'\0';
        if (!options.frames) options.frames = 1u << CurrentFrame;
    }
    return options;
}

void SaveOptions(const Options& options) {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, RegistryPath, 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &key, nullptr) != ERROR_SUCCESS) return;
    RegSetValueExW(key, SettingsValue, 0, REG_BINARY,
                   reinterpret_cast<const BYTE*>(&options), sizeof(options));
    RegCloseKey(key);
}


bool DocumentsFolder(wchar_t (&path)[MAX_PATH], bool create) {
    const int folder = CSIDL_PERSONAL | (create ? CSIDL_FLAG_CREATE : 0);
    if (FAILED(SHGetFolderPathW(nullptr, folder, nullptr, SHGFP_TYPE_CURRENT, path))) return false;
    const wchar_t suffix[] = L"\\SnapXP";
    const int length = lstrlenW(path);
    if (length + ARRAYSIZE(suffix) > MAX_PATH) return false;
    std::copy(suffix, suffix + ARRAYSIZE(suffix), path + length);
    if (!create || CreateDirectoryW(path, nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS && IsDirectory(path);
}
