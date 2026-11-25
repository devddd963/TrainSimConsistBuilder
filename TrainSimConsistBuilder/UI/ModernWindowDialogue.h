#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include <functional>
#include "CustomTitleBar.h"
#include "CustomScrollBar.h"

namespace ModernWindowTheme
{
    constexpr COLORREF Background         = RGB(20, 20, 20); // Main window surface
    constexpr COLORREF HeaderBackground   = RGB(26, 26, 26); // Top header
    constexpr COLORREF FooterBackground   = RGB(24, 24, 24); // Bottom footer
    constexpr COLORREF CardBackground     = RGB(28, 28, 28); // Card surface
    constexpr COLORREF CardHeaderBg       = RGB(34, 34, 34); // Card header
    constexpr COLORREF CardBorder         = RGB(46, 46, 46); // Card border
    constexpr COLORREF BorderLine         = RGB(42, 42, 42); // Dividers
    constexpr COLORREF TextPrimary        = RGB(245, 245, 245);
    constexpr COLORREF TextSecondary      = RGB(170, 170, 170);
    constexpr COLORREF TextMuted          = RGB(125, 125, 125);
    constexpr COLORREF AccentBlue         = RGB(0, 120, 215);
    constexpr COLORREF AccentHover        = RGB(20, 140, 235);
    constexpr COLORREF AccentPressed      = RGB(0, 100, 185);
    constexpr COLORREF StatusValid        = RGB(80, 200, 120); // Green
    constexpr COLORREF StatusMissing      = RGB(245, 80, 80);  // Red
    constexpr COLORREF RibbonBg           = RGB(52, 22, 27);   // Seamless Burgundy ribbon
    constexpr COLORREF RibbonBorder       = RGB(78, 32, 38);
}

// Forward declare host state
struct ModernWindowHostState;

struct ModernFooterButton
{
    int id = 0;
    std::wstring text;
    bool isPrimary = false;
    int widthDip = 120;
    const wchar_t* iconGlyph = nullptr;
};

struct ModernWindowCallbacks
{
    // Render content inside the scrollable view area
    std::function<void(HDC hdc, const RECT& rcView, int scrollOffsetY, ModernWindowHostState* pHost)> onPaintContent;

    // Return total content height for scroll calculations
    std::function<int(int viewWidth, ModernWindowHostState* pHost)> onCalculateContentHeight;

    // Mouse events inside content area (coordinates relative to client area)
    std::function<bool(POINT pt, HWND hWnd, ModernWindowHostState* pHost)> onMouseDown;
    std::function<bool(POINT pt, HWND hWnd, ModernWindowHostState* pHost)> onMouseMove;
    std::function<bool(POINT pt, HWND hWnd, ModernWindowHostState* pHost)> onMouseUp;

    // Tab switch notification
    std::function<void(int newTabIndex, ModernWindowHostState* pHost)> onTabChanged;

    // Footer button clicked
    std::function<void(int buttonId, HWND hWnd, ModernWindowHostState* pHost)> onButtonClicked;

    // Key events
    std::function<bool(WPARAM wParam, HWND hWnd, ModernWindowHostState* pHost)> onKeyDown;

    // Window destruction / cleanup
    std::function<void(ModernWindowHostState* pHost)> onDestroy;
};

struct ModernWindowConfig
{
    std::wstring windowTitle = L"Modern Window - TrainSim Consist Builder";
    std::wstring className = L"TSCB_ModernWindowDialogueClass";
    int defaultWidth = 880;
    int defaultHeight = 640;
    bool isModal = true;
    bool closeOnly = true;

    // Tabs in CustomTitleBarEx
    std::vector<TitleBarTabItem> tabs;
    int initialActiveTab = 0;

    // Sub-Header Ribbon - Baked into ModernWindowDialogue by default to merge seamlessly with active tab
    bool showRibbon = true;
    std::wstring ribbonTitle;
    std::wstring ribbonSubtitle;

    // Bottom Footer Bar & Action Buttons
    bool showFooter = true;
    int footerHeightDip = 52;
    std::vector<ModernFooterButton> footerButtons;

    // Custom user pointer & event callbacks
    void* userData = nullptr;
    ModernWindowCallbacks callbacks;
};

struct ModernWindowHostState
{
    HWND hWnd = NULL;
    HWND hParent = NULL;
    HWND hTitleBar = NULL;
    ModernWindowConfig config;

    // Standard GDI Fonts
    HFONT hFontTitle = NULL;
    HFONT hFontHeader = NULL;
    HFONT hFontSubTitle = NULL;
    HFONT hFontCardTitle = NULL;
    HFONT hFontMain = NULL;
    HFONT hFontBold = NULL;
    HFONT hFontMono = NULL;
    HFONT hFontIcon = NULL;
    HFONT hFontIconSmall = NULL;

    // Scrollbar & layout tracking
    CustomScrollBar scrollBar{ ScrollBarOrientation::Vertical };
    int totalContentHeight = 0;
    int scrollOffsetY = 0;

    // Footer buttons runtime state
    struct ButtonHitState
    {
        ModernFooterButton btn;
        RECT rc = { 0 };
        bool isHover = false;
        bool isPress = false;
    };
    std::vector<ButtonHitState> runtimeButtons;
    int hoveredBtnIdx = -1;
    int pressedBtnIdx = -1;

    // Active toast notification
    std::wstring toastMessage;
    DWORD toastExpireTick = 0;

    void ShowToast(const std::wstring& msg, DWORD durationMs = 2500)
    {
        toastMessage = msg;
        toastExpireTick = GetTickCount() + durationMs;
        if (hWnd && IsWindow(hWnd))
        {
            SetTimer(hWnd, 2002, 100, NULL);
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }

    void InvalidateContent()
    {
        if (hWnd && IsWindow(hWnd))
        {
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
};

// Creates and runs a Modern Window Dialog with stripped native titlebar, CustomTitleBarEx, and dark styling
HWND ShowModernWindowDialogue(HWND hWndParent, const ModernWindowConfig& config);
