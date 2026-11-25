#include "ModernWindowDialogue.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <algorithm>

#pragma comment(lib, "dwmapi.lib")

static HFONT CreateDpiFont(int pointSize, int weight, const wchar_t* faceName)
{
    LOGFONTW lf = { 0 };
    lf.lfHeight = -MulDiv(pointSize, GetDpiForSystem(), 72);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(lf.lfFaceName, faceName);
    return CreateFontIndirectW(&lf);
}

static void RestoreParentWindowFocus(HWND hParent)
{
    if (hParent && IsWindow(hParent))
    {
        EnableWindow(hParent, TRUE);
        SetForegroundWindow(hParent);
        SetFocus(hParent);
    }
}

static void DrawModernFluentButton(
    HDC hdc,
    const RECT& rc,
    const std::wstring& text,
    bool isHover,
    bool isPressed,
    bool isPrimary,
    HFONT hFont,
    HFONT hFontIcon = NULL,
    const wchar_t* iconGlyph = NULL)
{
    COLORREF bg, border, textColor;

    if (isPrimary)
    {
        if (isPressed)      bg = ModernWindowTheme::AccentPressed;
        else if (isHover)  bg = ModernWindowTheme::AccentHover;
        else               bg = ModernWindowTheme::AccentBlue;

        border = bg;
        textColor = ModernWindowTheme::TextPrimary;
    }
    else
    {
        if (isPressed)      bg = RGB(45, 45, 45);
        else if (isHover)  bg = RGB(38, 38, 38);
        else               bg = RGB(30, 30, 30);

        border = isHover ? RGB(70, 70, 70) : ModernWindowTheme::CardBorder;
        textColor = isHover ? ModernWindowTheme::TextPrimary : ModernWindowTheme::TextSecondary;
    }

    HBRUSH hbr = CreateSolidBrush(bg);
    HPEN hPen = CreatePen(PS_SOLID, 1, border);
    HBRUSH hOldB = (HBRUSH)SelectObject(hdc, hbr);
    HPEN hOldP = (HPEN)SelectObject(hdc, hPen);

    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);

    SelectObject(hdc, hOldB);
    SelectObject(hdc, hOldP);
    DeleteObject(hbr);
    DeleteObject(hPen);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textColor);

    int textX = rc.left;
    int textRight = rc.right;

    if (iconGlyph && hFontIcon)
    {
        HFONT hOldF = (HFONT)SelectObject(hdc, hFontIcon);
        int iconW = MulDiv(18, GetDpiForSystem(), 96);
        RECT rcIcon = { rc.left + MulDiv(10, GetDpiForSystem(), 96), rc.top, rc.left + MulDiv(10, GetDpiForSystem(), 96) + iconW, rc.bottom };
        DrawTextW(hdc, iconGlyph, -1, &rcIcon, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, hOldF);
        textX += iconW + MulDiv(6, GetDpiForSystem(), 96);
    }

    if (hFont)
    {
        HFONT hOldF = (HFONT)SelectObject(hdc, hFont);
        RECT rcText = { textX, rc.top, textRight, rc.bottom };
        DrawTextW(hdc, text.c_str(), -1, &rcText, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, hOldF);
    }
}

static LRESULT CALLBACK ModernWindowWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    ModernWindowHostState* pState = (ModernWindowHostState*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);

    switch (uMsg)
    {
    case WM_NCHITTEST:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        ScreenToClient(hWnd, &pt);
        RECT rcClient;
        GetClientRect(hWnd, &rcClient);

        if (!IsZoomed(hWnd))
        {
            int b = 6;
            if (pt.y < b && pt.x < b) return HTTOPLEFT;
            if (pt.y < b && pt.x >= rcClient.right - b) return HTTOPRIGHT;
            if (pt.y >= rcClient.bottom - b && pt.x < b) return HTBOTTOMLEFT;
            if (pt.y >= rcClient.bottom - b && pt.x >= rcClient.right - b) return HTBOTTOMRIGHT;
            if (pt.y < b) return HTTOP;
            if (pt.y >= rcClient.bottom - b) return HTBOTTOM;
            if (pt.x < b) return HTLEFT;
            if (pt.x >= rcClient.right - b) return HTRIGHT;
        }

        if (pt.y >= 0 && pt.y < 66)
        {
            if (pState && pState->hTitleBar && IsWindow(pState->hTitleBar))
            {
                LRESULT hit = SendMessageW(pState->hTitleBar, WM_NCHITTEST, 0, MAKELPARAM(pt.x, pt.y));
                if (hit == HTTRANSPARENT)
                {
                    return HTCAPTION;
                }
            }
        }

        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }

    case WM_NCCALCSIZE:
        if (wParam) return 0;
        break;

    case WM_NCPAINT:
        return 0;

    case WM_NCACTIVATE:
        return TRUE;

    case WM_NCCREATE:
    {
        LPCREATESTRUCTW lpcs = (LPCREATESTRUCTW)lParam;
        pState = (ModernWindowHostState*)lpcs->lpCreateParams;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pState);
        pState->hWnd = hWnd;
        return TRUE;
    }

    case WM_CREATE:
    {
        BOOL darkMode = TRUE;
        DwmSetWindowAttribute(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof(darkMode));

        pState->hFontTitle = CreateDpiFont(13, FW_SEMIBOLD, L"Segoe UI Variable Display");
        pState->hFontSubTitle = CreateDpiFont(10, FW_NORMAL, L"Segoe UI Variable Text");
        pState->hFontCardTitle = CreateDpiFont(10, FW_SEMIBOLD, L"Segoe UI Variable Text");
        pState->hFontMain = CreateDpiFont(10, FW_NORMAL, L"Segoe UI Variable Text");
        pState->hFontBold = CreateDpiFont(10, FW_SEMIBOLD, L"Segoe UI Variable Text");
        pState->hFontMono = CreateDpiFont(9, FW_NORMAL, L"Consolas");
        pState->hFontIcon = CreateDpiFont(16, FW_NORMAL, L"Segoe Fluent Icons");
        if (!pState->hFontIcon) pState->hFontIcon = CreateDpiFont(16, FW_NORMAL, L"Segoe MDL2 Assets");
        pState->hFontIconSmall = CreateDpiFont(12, FW_NORMAL, L"Segoe Fluent Icons");
        if (!pState->hFontIconSmall) pState->hFontIconSmall = CreateDpiFont(12, FW_NORMAL, L"Segoe MDL2 Assets");

        pState->scrollBar.SetAutoHide(true);
        pState->scrollBar.SetThumbColor(RGB(80, 80, 80), RGB(120, 120, 120), RGB(160, 160, 160));
        pState->scrollBar.SetGutterColor(ModernWindowTheme::Background);

        RECT rcClient;
        GetClientRect(hWnd, &rcClient);
        int w = rcClient.right > 0 ? rcClient.right : pState->config.defaultWidth;

        // Initialize runtime buttons
        pState->runtimeButtons.clear();
        for (const auto& btn : pState->config.footerButtons)
        {
            ModernWindowHostState::ButtonHitState s;
            s.btn = btn;
            pState->runtimeButtons.push_back(s);
        }

        pState->hTitleBar = CreateCustomTitleBarEx(
            hWnd,
            GetModuleHandleW(NULL),
            0, 0, w, 66,
            10001,
            pState->config.windowTitle.c_str(),
            pState->config.tabs
        );

        if (pState->hTitleBar)
        {
            CustomTitleBar_SetDarkMode(pState->hTitleBar, TRUE);
            CustomTitleBar_SetCloseOnly(pState->hTitleBar, pState->config.closeOnly ? TRUE : FALSE);
            CustomTitleBar_SetActiveTab(pState->hTitleBar, pState->config.initialActiveTab);
            SendMessage(pState->hTitleBar, WM_SIZE, SIZE_RESTORED, MAKELPARAM(w, 66));
            RedrawWindow(pState->hTitleBar, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        }

        return 0;
    }

    case WM_SIZE:
    {
        if (pState)
        {
            int w = LOWORD(lParam);
            int h = HIWORD(lParam);
            if (pState->hTitleBar && IsWindow(pState->hTitleBar))
            {
                SetWindowPos(pState->hTitleBar, NULL, 0, 0, w, 66, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_NOCOPYBITS);
                InvalidateRect(pState->hTitleBar, NULL, FALSE);
                UpdateWindow(pState->hTitleBar);
            }
            InvalidateRect(hWnd, NULL, FALSE);
            UpdateWindow(hWnd);
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return TRUE;

    case WM_PAINT:
    {
        if (!pState) break;
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rcClient;
        GetClientRect(hWnd, &rcClient);
        int w = rcClient.right;
        int h = rcClient.bottom;

        HDC hMemDC = CreateCompatibleDC(hdc);
        HBITMAP hMemBmp = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP hOldBmp = (HBITMAP)SelectObject(hMemDC, hMemBmp);

        // 1. Fill window background
        HBRUSH hbrBg = CreateSolidBrush(ModernWindowTheme::Background);
        FillRect(hMemDC, &rcClient, hbrBg);
        DeleteObject(hbrBg);

        SetBkMode(hMemDC, TRANSPARENT);

        int dpi = GetDpiForSystem();
        int ribbonY = 66;
        int ribbonH = pState->config.showRibbon ? MulDiv(46, dpi, 96) : 0;
        int topOffset = ribbonY + ribbonH;
        int footerH = pState->config.showFooter ? MulDiv(pState->config.footerHeightDip, dpi, 96) : 0;
        int padX = MulDiv(18, dpi, 96);

        // 2. Sub-Header Ribbon - Seamlessly merges with active burgundy tab
        if (pState->config.showRibbon)
        {
            RECT rcRibbon = { 0, ribbonY, w, topOffset };
            HBRUSH hbrTb = CreateSolidBrush(ModernWindowTheme::RibbonBg);
            FillRect(hMemDC, &rcRibbon, hbrTb);
            DeleteObject(hbrTb);

            HPEN hPenLine = CreatePen(PS_SOLID, 1, ModernWindowTheme::RibbonBorder);
            HPEN holdPen = (HPEN)SelectObject(hMemDC, hPenLine);
            MoveToEx(hMemDC, 0, topOffset, NULL);
            LineTo(hMemDC, w, topOffset);
            SelectObject(hMemDC, holdPen);
            DeleteObject(hPenLine);

            if (pState->hFontBold && !pState->config.ribbonTitle.empty())
            {
                HFONT hOldF = (HFONT)SelectObject(hMemDC, pState->hFontBold);
                SetTextColor(hMemDC, RGB(255, 255, 255));
                RECT rcName = { padX, ribbonY + MulDiv(4, dpi, 96), w - MulDiv(20, dpi, 96), ribbonY + MulDiv(24, dpi, 96) };
                DrawTextW(hMemDC, pState->config.ribbonTitle.c_str(), -1, &rcName, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);
                SelectObject(hMemDC, hOldF);
            }

            if (pState->hFontSubTitle && !pState->config.ribbonSubtitle.empty())
            {
                HFONT hOldF = (HFONT)SelectObject(hMemDC, pState->hFontSubTitle);
                SetTextColor(hMemDC, RGB(210, 185, 190));
                RECT rcSub = { padX, ribbonY + MulDiv(22, dpi, 96), w - MulDiv(20, dpi, 96), ribbonY + MulDiv(42, dpi, 96) };
                DrawTextW(hMemDC, pState->config.ribbonSubtitle.c_str(), -1, &rcSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);
                SelectObject(hMemDC, hOldF);
            }
        }

        // 3. Scrollable Content Area
        int viewAreaH = h - topOffset - footerH;
        int viewAreaW = w - (pState->scrollBar.IsVisible() ? MulDiv(14, dpi, 96) : 0);
        RECT rcView = { 0, topOffset, viewAreaW, h - footerH };

        if (pState->config.callbacks.onCalculateContentHeight)
        {
            pState->totalContentHeight = pState->config.callbacks.onCalculateContentHeight(viewAreaW, pState);
        }

        // Clip content to view area
        HRGN hRgnView = CreateRectRgn(0, topOffset, w, h - footerH);
        SelectClipRgn(hMemDC, hRgnView);

        if (pState->config.callbacks.onPaintContent)
        {
            pState->config.callbacks.onPaintContent(hMemDC, rcView, pState->scrollOffsetY, pState);
        }

        SelectClipRgn(hMemDC, NULL);
        DeleteObject(hRgnView);

        // 4. Custom Scrollbar
        RECT rcScrollBounds = { w - MulDiv(12, dpi, 96), topOffset + 1, w - 2, h - footerH };
        pState->scrollBar.SetBounds(rcScrollBounds);
        pState->scrollBar.SetRange(0, pState->totalContentHeight, viewAreaH);
        pState->scrollBar.SetVisible(pState->totalContentHeight > viewAreaH);
        if (pState->scrollBar.IsVisible())
        {
            pState->scrollBar.Paint(hMemDC, ModernWindowTheme::Background, ModernWindowTheme::Background);
        }

        // 5. Bottom Footer Bar
        if (pState->config.showFooter && footerH > 0)
        {
            RECT rcFooter = { 0, h - footerH, w, h };
            HBRUSH hbrFoot = CreateSolidBrush(ModernWindowTheme::FooterBackground);
            FillRect(hMemDC, &rcFooter, hbrFoot);
            DeleteObject(hbrFoot);

            HPEN hPenFoot = CreatePen(PS_SOLID, 1, ModernWindowTheme::BorderLine);
            HPEN hOldP3 = (HPEN)SelectObject(hMemDC, hPenFoot);
            MoveToEx(hMemDC, 0, h - footerH, NULL);
            LineTo(hMemDC, w, h - footerH);
            SelectObject(hMemDC, hOldP3);
            DeleteObject(hPenFoot);

            int btnH = MulDiv(32, dpi, 96);
            int btnY = h - footerH + (footerH - btnH) / 2;
            int btnGap = MulDiv(10, dpi, 96);

            // Lay out footer buttons: non-primary on left/center-right, primary on far right
            // Group 1: Non-primary buttons starting on left
            int curLeftX = padX;
            // Group 2: Buttons placed right-aligned
            int curRightX = w - padX;

            for (int i = (int)pState->runtimeButtons.size() - 1; i >= 0; --i)
            {
                auto& btnState = pState->runtimeButtons[i];
                int btnW = MulDiv(btnState.btn.widthDip, dpi, 96);

                if (btnState.btn.isPrimary)
                {
                    curRightX -= btnW;
                    btnState.rc = { curRightX, btnY, curRightX + btnW, btnY + btnH };
                    curRightX -= btnGap;
                }
            }

            for (size_t i = 0; i < pState->runtimeButtons.size(); ++i)
            {
                auto& btnState = pState->runtimeButtons[i];
                if (!btnState.btn.isPrimary)
                {
                    int btnW = MulDiv(btnState.btn.widthDip, dpi, 96);
                    btnState.rc = { curLeftX, btnY, curLeftX + btnW, btnY + btnH };
                    curLeftX += btnW + btnGap;
                }
            }

            for (const auto& btnState : pState->runtimeButtons)
            {
                DrawModernFluentButton(
                    hMemDC,
                    btnState.rc,
                    btnState.btn.text,
                    btnState.isHover,
                    btnState.isPress,
                    btnState.btn.isPrimary,
                    btnState.btn.isPrimary ? pState->hFontBold : pState->hFontMain,
                    pState->hFontIconSmall,
                    btnState.btn.iconGlyph
                );
            }
        }

        // 6. 1px Outer Window Border
        HPEN hPenBorder = CreatePen(PS_SOLID, 1, RGB(55, 55, 55));
        HBRUSH hNull = (HBRUSH)GetStockObject(NULL_BRUSH);
        HPEN hOldP4 = (HPEN)SelectObject(hMemDC, hPenBorder);
        HBRUSH hOldB4 = (HBRUSH)SelectObject(hMemDC, hNull);
        Rectangle(hMemDC, 0, 0, w, h);
        SelectObject(hMemDC, hOldB4);
        SelectObject(hMemDC, hOldP4);
        DeleteObject(hPenBorder);

        // 7. Toast Notification Overlay
        DWORD now = GetTickCount();
        if (!pState->toastMessage.empty() && now < pState->toastExpireTick)
        {
            int maxW = MulDiv(600, dpi, 96);
            int curW = w - MulDiv(36, dpi, 96);
            int toastW = (curW < maxW) ? curW : maxW;
            int toastH = MulDiv(42, dpi, 96);
            int toastX = (w - toastW) / 2;
            int toastY = h - footerH - toastH - MulDiv(10, dpi, 96);

            RECT rcToast = { toastX, toastY, toastX + toastW, toastY + toastH };
            HBRUSH hbrToastBg = CreateSolidBrush(RGB(28, 28, 34));
            HPEN hPenToastBorder = CreatePen(PS_SOLID, 1, RGB(80, 200, 120));
            HBRUSH hOldBToast = (HBRUSH)SelectObject(hMemDC, hbrToastBg);
            HPEN hOldPToast = (HPEN)SelectObject(hMemDC, hPenToastBorder);
            RoundRect(hMemDC, rcToast.left, rcToast.top, rcToast.right, rcToast.bottom, 8, 8);
            SelectObject(hMemDC, hOldBToast);
            SelectObject(hMemDC, hOldPToast);
            DeleteObject(hbrToastBg);
            DeleteObject(hPenToastBorder);

            if (pState->hFontIcon)
            {
                HFONT hOldF = (HFONT)SelectObject(hMemDC, pState->hFontIcon);
                SetTextColor(hMemDC, RGB(80, 200, 120));
                RECT rcTIcon = { rcToast.left + MulDiv(10, dpi, 96), rcToast.top, rcToast.left + MulDiv(34, dpi, 96), rcToast.bottom };
                DrawTextW(hMemDC, L"\xE73E", -1, &rcTIcon, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(hMemDC, hOldF);
            }

            if (pState->hFontBold)
            {
                HFONT hOldF = (HFONT)SelectObject(hMemDC, pState->hFontBold);
                SetTextColor(hMemDC, ModernWindowTheme::TextPrimary);
                RECT rcTBody = { rcToast.left + MulDiv(38, dpi, 96), rcToast.top, rcToast.right - MulDiv(12, dpi, 96), rcToast.bottom };
                DrawTextW(hMemDC, pState->toastMessage.c_str(), -1, &rcTBody, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);
                SelectObject(hMemDC, hOldF);
            }
        }

        BitBlt(hdc, 0, 0, w, h, hMemDC, 0, 0, SRCCOPY);
        SelectObject(hMemDC, hOldBmp);
        DeleteObject(hMemBmp);
        DeleteDC(hMemDC);

        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_TIMER:
    {
        if (wParam == 2002 && pState)
        {
            if (GetTickCount() >= pState->toastExpireTick)
            {
                pState->toastMessage.clear();
                KillTimer(hWnd, 2002);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;
        }
        break;
    }

    case WM_MOUSEWHEEL:
    {
        if (!pState) break;
        short delta = GET_WHEEL_DELTA_WPARAM(wParam);
        int step = MulDiv(40, GetDpiForSystem(), 96);
        int maxScroll = pState->scrollBar.GetMaxScrollPos();

        if (delta > 0) pState->scrollOffsetY -= step;
        else pState->scrollOffsetY += step;

        pState->scrollOffsetY = std::clamp(pState->scrollOffsetY, 0, maxScroll);
        pState->scrollBar.SetPos(pState->scrollOffsetY);
        pState->scrollBar.TriggerActivity(hWnd);
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    }

    case WM_MOUSEMOVE:
    {
        if (!pState) break;
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        POINT pt = { x, y };
        bool needRedraw = false;

        if (pState->scrollBar.IsVisible() && pState->scrollBar.OnMouseMove(pt, hWnd))
        {
            pState->scrollOffsetY = pState->scrollBar.GetPos();
            needRedraw = true;
        }

        // Footer buttons hover tracking
        int newHoverIdx = -1;
        for (size_t i = 0; i < pState->runtimeButtons.size(); ++i)
        {
            if (PtInRect(&pState->runtimeButtons[i].rc, pt))
            {
                newHoverIdx = (int)i;
                break;
            }
        }

        if (newHoverIdx != pState->hoveredBtnIdx)
        {
            if (pState->hoveredBtnIdx >= 0 && (size_t)pState->hoveredBtnIdx < pState->runtimeButtons.size())
            {
                pState->runtimeButtons[pState->hoveredBtnIdx].isHover = false;
            }
            pState->hoveredBtnIdx = newHoverIdx;
            if (pState->hoveredBtnIdx >= 0 && (size_t)pState->hoveredBtnIdx < pState->runtimeButtons.size())
            {
                pState->runtimeButtons[pState->hoveredBtnIdx].isHover = true;
            }
            needRedraw = true;
        }

        // Content area callback
        if (pState->config.callbacks.onMouseMove)
        {
            if (pState->config.callbacks.onMouseMove(pt, hWnd, pState))
            {
                needRedraw = true;
            }
        }

        TRACKMOUSEEVENT tme = { sizeof(TRACKMOUSEEVENT), TME_LEAVE, hWnd, 0 };
        TrackMouseEvent(&tme);

        if (needRedraw)
        {
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_MOUSELEAVE:
    {
        if (pState)
        {
            bool redraw = false;
            if (pState->scrollBar.IsVisible() && pState->scrollBar.OnMouseLeave(hWnd)) redraw = true;
            if (pState->hoveredBtnIdx >= 0 && (size_t)pState->hoveredBtnIdx < pState->runtimeButtons.size())
            {
                pState->runtimeButtons[pState->hoveredBtnIdx].isHover = false;
                pState->hoveredBtnIdx = -1;
                redraw = true;
            }
            if (redraw) InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONDOWN:
    {
        if (!pState) break;
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        POINT pt = { x, y };

        if (pState->scrollBar.IsVisible() && pState->scrollBar.OnLButtonDown(pt, hWnd))
        {
            pState->scrollOffsetY = pState->scrollBar.GetPos();
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        // Footer button down
        for (size_t i = 0; i < pState->runtimeButtons.size(); ++i)
        {
            if (PtInRect(&pState->runtimeButtons[i].rc, pt))
            {
                pState->pressedBtnIdx = (int)i;
                pState->runtimeButtons[i].isPress = true;
                SetCapture(hWnd);
                InvalidateRect(hWnd, NULL, FALSE);
                return 0;
            }
        }

        // Content click callback
        if (pState->config.callbacks.onMouseDown)
        {
            if (pState->config.callbacks.onMouseDown(pt, hWnd, pState))
            {
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }
        return 0;
    }

    case WM_LBUTTONUP:
    {
        if (!pState) break;
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        POINT pt = { x, y };

        if (pState->scrollBar.IsVisible() && pState->scrollBar.OnLButtonUp(pt, hWnd))
        {
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        if (pState->pressedBtnIdx >= 0)
        {
            int idx = pState->pressedBtnIdx;
            pState->pressedBtnIdx = -1;
            ReleaseCapture();

            if ((size_t)idx < pState->runtimeButtons.size())
            {
                pState->runtimeButtons[idx].isPress = false;
                if (PtInRect(&pState->runtimeButtons[idx].rc, pt))
                {
                    int clickedId = pState->runtimeButtons[idx].btn.id;
                    if (pState->config.callbacks.onButtonClicked)
                    {
                        pState->config.callbacks.onButtonClicked(clickedId, hWnd, pState);
                    }
                }
            }
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        if (pState->config.callbacks.onMouseUp)
        {
            if (pState->config.callbacks.onMouseUp(pt, hWnd, pState))
            {
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }
        return 0;
    }

    case WM_COMMAND:
    {
        WORD code = HIWORD(wParam);
        WORD id = LOWORD(wParam);
        if (id == 10001 && code == 0) // Title bar close button
        {
            RestoreParentWindowFocus(pState ? pState->hParent : GetWindow(hWnd, GW_OWNER));
            DestroyWindow(hWnd);
            return 0;
        }
        break;
    }

    case WM_TITLEBAR_TABCHANGED:
    {
        if (pState && pState->config.callbacks.onTabChanged)
        {
            int newTab = (int)wParam;
            pState->config.callbacks.onTabChanged(newTab, pState);
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_KEYDOWN:
    {
        if (pState && pState->config.callbacks.onKeyDown)
        {
            if (pState->config.callbacks.onKeyDown(wParam, hWnd, pState))
            {
                return 0;
            }
        }
        if (wParam == VK_ESCAPE)
        {
            RestoreParentWindowFocus(pState ? pState->hParent : GetWindow(hWnd, GW_OWNER));
            DestroyWindow(hWnd);
            return 0;
        }
        break;
    }

    case WM_DESTROY:
    {
        if (pState)
        {
            if (pState->config.callbacks.onDestroy)
            {
                pState->config.callbacks.onDestroy(pState);
            }

            RestoreParentWindowFocus(pState->hParent ? pState->hParent : GetWindow(hWnd, GW_OWNER));
            if (pState->hFontTitle) DeleteObject(pState->hFontTitle);
            if (pState->hFontHeader) DeleteObject(pState->hFontHeader);
            if (pState->hFontSubTitle) DeleteObject(pState->hFontSubTitle);
            if (pState->hFontCardTitle) DeleteObject(pState->hFontCardTitle);
            if (pState->hFontMain) DeleteObject(pState->hFontMain);
            if (pState->hFontBold) DeleteObject(pState->hFontBold);
            if (pState->hFontMono) DeleteObject(pState->hFontMono);
            if (pState->hFontIcon) DeleteObject(pState->hFontIcon);
            if (pState->hFontIconSmall) DeleteObject(pState->hFontIconSmall);

            delete pState;
        }
        return 0;
    }

    case WM_NCDESTROY:
    {
        HWND hOwner = GetWindow(hWnd, GW_OWNER);
        if (hOwner && IsWindow(hOwner))
        {
            RestoreParentWindowFocus(hOwner);
        }
        break;
    }
    }

    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

HWND ShowModernWindowDialogue(HWND hWndParent, const ModernWindowConfig& config)
{
    HINSTANCE hInstance = GetModuleHandle(NULL);

    WNDCLASSEXW wcex = { sizeof(WNDCLASSEXW) };
    if (!GetClassInfoExW(hInstance, config.className.c_str(), &wcex))
    {
        wcex.cbSize = sizeof(WNDCLASSEXW);
        wcex.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        wcex.lpfnWndProc = ModernWindowWndProc;
        wcex.hInstance = hInstance;
        wcex.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(107));
        wcex.hIconSm = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(107), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
        if (!wcex.hIconSm) wcex.hIconSm = LoadIconW(hInstance, MAKEINTRESOURCEW(108));
        wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
        wcex.hbrBackground = NULL;
        wcex.lpszClassName = config.className.c_str();
        RegisterClassExW(&wcex);
    }

    ModernWindowHostState* pState = new ModernWindowHostState();
    pState->hParent = hWndParent;
    pState->config = config;

    int dpi = GetDpiForSystem();
    int width = MulDiv(config.defaultWidth, dpi, 96);
    int height = MulDiv(config.defaultHeight, dpi, 96);

    RECT rcParent;
    if (hWndParent && IsWindow(hWndParent))
    {
        GetWindowRect(hWndParent, &rcParent);
    }
    else
    {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcParent, 0);
    }
    int x = rcParent.left + (rcParent.right - rcParent.left - width) / 2;
    int y = rcParent.top + (rcParent.bottom - rcParent.top - height) / 2;

    HWND hWnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        config.className.c_str(),
        config.windowTitle.c_str(),
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        x, y, width, height,
        hWndParent, NULL, hInstance, pState);

    if (hWnd)
    {
        HICON hIconBig = (HICON)GetClassLongPtrW(hWnd, GCLP_HICON);
        HICON hIconSm = (HICON)GetClassLongPtrW(hWnd, GCLP_HICONSM);
        if (hIconBig) SendMessageW(hWnd, WM_SETICON, ICON_BIG, (LPARAM)hIconBig);
        if (hIconSm)  SendMessageW(hWnd, WM_SETICON, ICON_SMALL, (LPARAM)hIconSm);

        // DWM Rounded Corners & Dark Mode
        DWORD corner = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(hWnd, (DWMWINDOWATTRIBUTE)33, &corner, sizeof(corner));
        BOOL useDark = TRUE;
        DwmSetWindowAttribute(hWnd, (DWMWINDOWATTRIBUTE)20, &useDark, sizeof(useDark));

#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
        COLORREF borderColor = RGB(55, 55, 62);
        DwmSetWindowAttribute(hWnd, (DWMWINDOWATTRIBUTE)DWMWA_BORDER_COLOR, &borderColor, sizeof(borderColor));

        MARGINS margins = { 0, 0, 0, 0 };
        DwmExtendFrameIntoClientArea(hWnd, &margins);

        SetWindowPos(hWnd, NULL, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

        if (config.isModal && hWndParent && IsWindow(hWndParent))
        {
            EnableWindow(hWndParent, FALSE);
        }

        ShowWindow(hWnd, SW_SHOW);
        UpdateWindow(hWnd);
        SetFocus(hWnd);

        if (config.isModal)
        {
            MSG msg;
            while (IsWindow(hWnd) && GetMessageW(&msg, NULL, 0, 0))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        return hWnd;
    }
    else
    {
        delete pState;
        return NULL;
    }
}
