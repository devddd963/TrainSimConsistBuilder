#pragma once
#include <windows.h>

enum class ProgressBarStyle
{
    Strip, // 3px edge bar (used in deck headers)
    Pill   // Rounded Fluent pill bar (used in dialogs & updater)
};

namespace ProgressBar
{
    // Direct GDI renderer (shared by deck headers and the standalone Win32 control).
    // indeterminatePhase is in [0.0, 1.0) when indeterminate == true.
    void Draw(
        HDC hdc,
        const RECT& rc,
        double ratio,
        bool isActive = true,
        ProgressBarStyle style = ProgressBarStyle::Strip,
        bool indeterminate = false,
        double indeterminatePhase = 0.0);

    // Convenience wrapper for integer current/total counters.
    void DrawCounts(
        HDC hdc,
        const RECT& rc,
        size_t current,
        size_t total,
        bool isActive = true,
        ProgressBarStyle style = ProgressBarStyle::Strip);
}

// Standalone Fluent ProgressBar child control (window class: TSCB_ModernProgressBar)
HWND CreateModernProgressBar(
    HWND hParent,
    int x,
    int y,
    int width,
    int height,
    int controlId,
    ProgressBarStyle style = ProgressBarStyle::Pill);

void ModernProgressBar_SetProgress(HWND hProgress, double ratio);
void ModernProgressBar_SetIndeterminate(HWND hProgress, bool indeterminate);
void ModernProgressBar_SetActive(HWND hProgress, bool isActive);
