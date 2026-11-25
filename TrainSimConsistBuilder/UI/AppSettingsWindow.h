#pragma once

#include <windows.h>

// Displays the modern App Settings Dialog (modal) using the reusable ModernWindowDialogue template
void ShowAppSettingsDialog(HWND hWndParent);
bool AppSettings_IsActive();
