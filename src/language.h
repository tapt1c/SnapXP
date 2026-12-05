#pragma once

#include <windows.h>

enum class Language : UINT { Russian, English };

void SetInterfaceLanguage(Language language);
const wchar_t* Tr(const wchar_t* text);
void TranslateWindowLabels(HWND parent);
void TranslateCombo(HWND combo);
