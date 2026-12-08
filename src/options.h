#pragma once
#include <windows.h>
#include <commctrl.h>
#include "language.h"

enum OutputMode { ManualOutput, DiskOutput, ClipboardOutput };
enum FrameStyle { CurrentFrame, LightFrame, DarkFrame, TransparentFrame, MaskFrame };

struct Options {
    UINT output = DiskOutput;
    wchar_t folder[MAX_PATH] = {};
    UINT width = 0, height = 0;
    UINT canvasWidth = 0, canvasHeight = 0;
    UINT delay = 0;
    UINT hotkey = VK_SNAPSHOT | (HOTKEYF_CONTROL << 8);
    UINT titleState = 0;
    UINT frames = 1u << CurrentFrame;
    BOOL pointer = FALSE;
    BOOL standardSmoothing = FALSE;
    BOOL noSystemShadow = FALSE;
    BOOL centered = FALSE;
    BOOL advanced = FALSE;
    BOOL reservedCloseToTray = TRUE; // Retain the layout of older registry settings.
    Language language = Language::Russian;
    BOOL officeStyle = TRUE;
    BOOL copyAfterCapture = FALSE;
};

bool EditOptions(HWND owner, HINSTANCE instance, Options& options, int hotkeyId, HICON appIcon);
bool RegisterCaptureKey(HWND owner, int id, UINT key);
Options LoadOptions();
void SaveOptions(const Options& options);
bool DocumentsFolder(wchar_t (&path)[MAX_PATH], bool create);
