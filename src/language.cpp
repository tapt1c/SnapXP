#include "language.h"

#include <commctrl.h>
#include <vector>

namespace {
Language current = Language::Russian;
struct Translation {
    const wchar_t* russian;
    const wchar_t* english;
};

const Translation Strings[] = {
    {L"Программа", L"Program"},
    {L"Варианты PNG:", L"PNG variants:"},
    {L"Укажите обе стороны холста размером до 8192 пикселей.", L"Enter both canvas dimensions up to 8192 pixels."},
    {L"Изображение PNG (*.png)", L"PNG image (*.png)"},
    {L"Не удалось открыть папку со снимками.", L"Could not open the screenshot folder."},
    {L"Снимок сохранён. Нажмите, чтобы открыть папку.", L"Screenshot saved. Click to open its folder."},
    {L"Часть снимков сохранена. Нажмите, чтобы открыть папку.", L"Some screenshots were saved. Click to open their folder."},
    {L"Создать", L"New"},
    {L"Снять окно", L"Capture window"},
    {L"Выделить область", L"Select region"},
    {L"Снять экран", L"Capture screen"},
    {L"Снять панель", L"Capture taskbar"},
    {L"Выбрать элемент", L"Select control"},
    {L"Откройте окно приложения и обновите список.", L"Open an app window, then click Refresh."},
    {L"Выберите нужное окно из списка.", L"Choose a window from the list."},
    {L"Выделите область мышью. Esc — отмена.", L"Drag to select a region. Esc cancels."},
    {L"Снимок всего рабочего стола.", L"Capture the entire desktop."},
    {L"Снимок основной панели задач.", L"Capture the main taskbar."},
    {L"Щёлкните по нужному окну. Esc — отмена.", L"Click a window. Esc cancels."},
    {L"Щёлкните по элементу окна. Esc — отмена.", L"Click a control. Esc cancels."},
    {L"%u × %u пикс.", L"%u × %u px"},
    {L"Холст слишком мал или снимок не удалось оформить.", L"The canvas is too small or the image could not be composed."},
    {L"Выберите режим захвата.", L"Choose a capture mode."},
    {L"Снимок не получен. Покажите панель задач и попробуйте ещё раз.", L"Capture failed. Show the taskbar and try again."},
    {L"Снимок не получен. Попробуйте режим «Видимые пиксели экрана».", L"Capture failed. Try Visible screen pixels."},
    {L"PNG сохранён в выбранную папку.", L"PNG saved to the selected folder."},
    {L"Не все PNG удалось сохранить.", L"Some PNG files could not be saved."},
    {L"Снимок скопирован.", L"Screenshot copied."},
    {L"Буфер обмена недоступен.", L"The clipboard is unavailable."},
    {L"Панель задач скрыта. Покажите её перед съёмкой.", L"Show the taskbar before capturing it."},
    {L"Окно закрылось или свёрнуто. Выберите другое окно.", L"The window closed or was minimized. Choose another window."},
    {L"Окно приложения", L"App window"},
    {L"Элемент окна", L"Window control"},
    {L"Область экрана", L"Screen region"},
    {L"Весь экран", L"Full screen"},
    {L"Панель задач", L"Taskbar"},
    {L"Обновить", L"Refresh"},
    {L"Видимые пиксели экрана", L"Visible screen pixels"},
    {L"Включить указатель мыши", L"Include mouse pointer"},
    {L"Задержка, с", L"Delay, sec"},
    {L"Прозрачный фон", L"Transparent background"},
    {L"Тень", L"Shadow"},
    {L"Отступ, пикс.", L"Padding, px"},
    {L"Цвет фона", L"Background color"},
    {L"Сохранить PNG…", L"Save PNG…"},
    {L"Копировать", L"Copy"},
    {L"О программе", L"About"},
    {L"Расширенный вид", L"Advanced view"},
    {L"Настройки…", L"Settings…"},
    {L"Папка", L"Folder"},
    {L"Ещё", L"More"},
    {L"Без задержки", L"No delay"},
    {L"1 секунда", L"1 second"},
    {L"2 секунды", L"2 seconds"},
    {L"3 секунды", L"3 seconds"},
    {L"5 секунд", L"5 seconds"},
    {L"Своя задержка", L"Custom delay"},
    {L"PNG сохранён.", L"PNG saved."},
    {L"Не удалось сохранить PNG.", L"Could not save the PNG."},
    {L"Простой вид", L"Simple view"},
    {L"Выйти из SnapXP", L"Exit SnapXP"},
    {L"Открыть SnapXP", L"Open SnapXP"},
    {L"Папка снимков", L"Screenshot folder"},
    {L"Захват", L"Capture"},
    {L"Оформление", L"Appearance"},
    {L"Предпросмотр", L"Preview"},
    {L"Здесь появится снимок", L"Your screenshot will appear here"},
    {L"Папка со снимками недоступна.", L"The screenshot folder is unavailable."},
    {L"Не удалось открыть буфер обмена.", L"Could not open the clipboard."},
    {L"Автор идеи - Даниэль Мысливец\nСоздание снимков разных частей экрана", L"Original idea by Daniel Myslivets\nCapture different parts of the screen"},
    {L"Горячая клавиша занята. Используйте кнопку захвата.", L"The hotkey is in use. Use the capture button."},
    {L"Не удалось запустить SnapXP.", L"Could not start SnapXP."},
    {L"Куда сохранять PNG?", L"Where should PNG files be saved?"},
    {L"Выберите существующую папку или оставьте поле пустым для «Мои документы\\SnapXP».", L"Choose an existing folder or leave the field blank for Documents\\SnapXP."},
    {L"Отметьте хотя бы один вариант PNG.", L"Select at least one PNG variant."},
    {L"Укажите обе стороны размером до 8192 пикселей. Для исходного размера окна введите 0 × 0.", L"Enter both dimensions up to 8192 pixels. Use 0 × 0 to keep the original window size."},
    {L"Задержка должна быть от 0 до 30 секунд.", L"The delay must be between 0 and 30 seconds."},
    {L"Сочетание занято или недоступно.", L"The hotkey is already in use or unavailable."},
    {L"Не удалось изменить запуск SnapXP вместе с Windows.", L"Could not change whether SnapXP starts with Windows."},
    {L"Настройки SnapXP", L"SnapXP Settings"},
    {L"Только предпросмотр", L"Preview only"},
    {L"Сохранить PNG на диск", L"Save PNG to disk"},
    {L"Копировать в буфер", L"Copy to clipboard"},
    {L"Текущая", L"Current"},
    {L"Как у активного окна", L"Active window"},
    {L"Как у неактивного окна", L"Inactive window"},
    {L"Сохранение", L"Output"},
    {L"Также копировать снимок в буфер", L"Also copy the screenshot to the clipboard"},
    {L"Протяните рамку мышью. Esc — отмена.", L"Drag to select an area. Esc to cancel."},
    {L"Щёлкните по элементу. Esc — отмена.", L"Click an element. Esc to cancel."},
    {L"Щёлкните по окну. Esc — отмена.", L"Click a window. Esc to cancel."},
    {L"После захвата:", L"After capture:"},
    {L"Обзор…", L"Browse…"},
    {L"Размер окна:", L"Window size:"},
    {L"0 × 0 — исходный размер", L"0 × 0 keeps the original size"},
    {L"Задержка, с:", L"Delay, sec:"},
    {L"Указатель мыши", L"Mouse pointer"},
    {L"Заменять ClearType обычным", L"Use standard font smoothing"},
    {L"Скрывать системные тени", L"Hide system shadows"},
    {L"Размер PNG:", L"PNG size:"},
    {L"По размеру снимка", L"Fit to screenshot"},
    {L"По центру заданного холста", L"Center on a custom canvas"},
    {L"Горячая клавиша", L"Hotkey"},
    {L"Как в предпросмотре", L"As previewed"},
    {L"Светлый фон", L"Light background"},
    {L"Тёмный фон", L"Dark background"},
    {L"Чёрная маска окна", L"Black window mask"},
    {L"Рамка окна:", L"Window frame:"},
    {L"Запускать с Windows без окна", L"Start with Windows in the background"},
    {L"Закрывать окно в трей", L"Close window to the notification area"},
    {L"Отмена", L"Cancel"},
    {L"Оформление Office 2003", L"Office 2003 style"},
    {L"Язык интерфейса:", L"Interface language:"},
};

BOOL CALLBACK TranslateLabel(HWND child, LPARAM) {
    wchar_t kind[16];
    if (!GetClassNameW(child, kind, ARRAYSIZE(kind))) return TRUE;
    if (lstrcmpiW(kind, L"Button") && lstrcmpiW(kind, L"Static")) return TRUE;
    wchar_t label[512];
    GetWindowTextW(child, label, ARRAYSIZE(label));
    const wchar_t* translation = Tr(label);
    if (translation != label) SetWindowTextW(child, translation);
    return TRUE;
}
}

void SetInterfaceLanguage(Language language) {
    current = language;
}

const wchar_t* Tr(const wchar_t* text) {
    for (const auto& entry : Strings) {
        if (!lstrcmpW(text, entry.russian) || !lstrcmpW(text, entry.english)) {
            return current == Language::English ? entry.english : entry.russian;
        }
    }
    return text;
}

void TranslateWindowLabels(HWND parent) {
    EnumChildWindows(parent, TranslateLabel, 0);
}

void TranslateCombo(HWND combo) {
    const LRESULT selection = SendMessageW(combo, CB_GETCURSEL, 0, 0);
    const LRESULT count = SendMessageW(combo, CB_GETCOUNT, 0, 0);
    std::vector<const wchar_t*> translations;
    for (LRESULT index = 0; index < count; ++index) {
        wchar_t label[128];
        const LRESULT length = SendMessageW(combo, CB_GETLBTEXTLEN, index, 0);
        if (length < 0 || length >= static_cast<LRESULT>(ARRAYSIZE(label)) ||
            SendMessageW(combo, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(label)) == CB_ERR) return;
        const wchar_t* translation = Tr(label);
        if (translation == label) return;
        translations.push_back(translation);
    }
    SendMessageW(combo, CB_RESETCONTENT, 0, 0);
    for (const wchar_t* translation : translations) {
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(translation));
    }
    SendMessageW(combo, CB_SETCURSEL, selection, 0);
}
