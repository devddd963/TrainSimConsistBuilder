#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <functional>
#include <atomic>

struct ModernMsgBoxCustomButton {
    int id;
    std::wstring text;
    bool isDefault;
};

// Modern Windows 11 Fluent Message Box
int ShowModernMessageBox(HWND hWndParent, LPCWSTR lpText, LPCWSTR lpCaption, UINT uType);
int ShowModernMessageBoxEx(HWND hWndParent, LPCWSTR lpText, LPCWSTR lpCaption, const std::vector<ModernMsgBoxCustomButton>& customButtons, UINT uType = MB_ICONINFORMATION);
int ShowModernMessageBoxWithCheckbox(HWND hWndParent, LPCWSTR lpText, LPCWSTR lpCaption, LPCWSTR lpCheckboxText, bool* pbChecked, UINT uType = MB_ICONINFORMATION);
int ShowModernMessageBoxExWithCheckbox(HWND hWndParent, LPCWSTR lpText, LPCWSTR lpCaption, const std::vector<ModernMsgBoxCustomButton>& customButtons, LPCWSTR lpCheckboxText, bool* pbChecked, UINT uType = MB_ICONINFORMATION);

// Modern Fluent Progress Dialog (shares ProgressBar control + ModernMessageBox theme)
struct ModernProgressController
{
    HWND hDialog = NULL;
    HWND hProgressBar = NULL;
    std::atomic<bool> cancelled{ false };
};

void ModernProgress_SetStatus(ModernProgressController* ctrl, LPCWSTR lpStatusText);
void ModernProgress_SetDetail(ModernProgressController* ctrl, LPCWSTR lpDetailText);
void ModernProgress_SetProgress(ModernProgressController* ctrl, double ratio);
void ModernProgress_SetIndeterminate(ModernProgressController* ctrl, bool indeterminate);
bool ModernProgress_IsCancelled(const ModernProgressController* ctrl);

bool RunModernProgressDialog(
    HWND hWndParent,
    LPCWSTR lpCaption,
    LPCWSTR lpInitialStatus,
    std::function<bool(ModernProgressController*)> workerFn);
