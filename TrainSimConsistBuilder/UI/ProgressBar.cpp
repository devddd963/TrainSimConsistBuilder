#include "ProgressBar.h"
#include "UITheme.h"
#include <algorithm>
#include <cmath>

namespace ProgressBar
{
    void Draw(
        HDC hdc,
        const RECT& rc,
        double ratio,
        bool isActive,
        ProgressBarStyle style,
        bool indeterminate,
        double indeterminatePhase)
    {
        if (!hdc) return;
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        ratio = (std::max)(0.0, (std::min)(1.0, ratio));

        const COLORREF trackColor  = isActive ? RGB(16, 40, 68) : RGB(44, 44, 52);
        const COLORREF borderColor = isActive ? RGB(36, 76, 120) : RGB(62, 62, 72);
        const COLORREF fillColor   = RGB(0, 145, 255);

        if (style == ProgressBarStyle::Strip)
        {
            const int barHeight = (std::min)(3, h);
            RECT rcTrack = { rc.left, rc.bottom - barHeight, rc.right, rc.bottom };
            HBRUSH hbrTrack = CreateSolidBrush(trackColor);
            FillRect(hdc, &rcTrack, hbrTrack);
            DeleteObject(hbrTrack);

            if (indeterminate)
            {
                int segW = (std::max)(24, w / 4);
                int travel = w + segW;
                int xStart = rc.left + static_cast<int>(indeterminatePhase * travel) - segW;
                RECT rcFill = {
                    (std::max)(rc.left, static_cast<LONG>(xStart)),
                    static_cast<LONG>(rc.bottom - barHeight),
                    (std::min)(rc.right, static_cast<LONG>(xStart + segW)),
                    rc.bottom
                };
                if (rcFill.right > rcFill.left)
                {
                    HBRUSH hbrFill = CreateSolidBrush(fillColor);
                    FillRect(hdc, &rcFill, hbrFill);
                    DeleteObject(hbrFill);
                }
            }
            else
            {
                int fillW = static_cast<int>(static_cast<double>(w) * ratio + 0.5);
                if (fillW > 0)
                {
                    RECT rcFill = { rc.left, rc.bottom - barHeight, (std::min)(rc.right, static_cast<LONG>(rc.left + fillW)), rc.bottom };
                    HBRUSH hbrFill = CreateSolidBrush(fillColor);
                    FillRect(hdc, &rcFill, hbrFill);
                    DeleteObject(hbrFill);
                }
            }
            return;
        }

        // Pill style (rounded track + rounded fill)
        int radius = (std::min)(h, 8);
        HBRUSH hbrTrack = CreateSolidBrush(trackColor);
        HPEN hPenTrack = CreatePen(PS_SOLID, 1, borderColor);
        HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, hbrTrack);
        HPEN hOldPen = (HPEN)SelectObject(hdc, hPenTrack);
        RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
        SelectObject(hdc, hOldPen);
        SelectObject(hdc, hOldBr);
        DeleteObject(hPenTrack);
        DeleteObject(hbrTrack);

        RECT rcInner = { rc.left + 1, rc.top + 1, rc.right - 1, rc.bottom - 1 };
        int innerW = rcInner.right - rcInner.left;
        int innerH = rcInner.bottom - rcInner.top;
        if (innerW <= 0 || innerH <= 0) return;

        int innerRadius = (std::min)(innerH, 6);
        int savedDC = SaveDC(hdc);
        IntersectClipRect(hdc, rcInner.left, rcInner.top, rcInner.right, rcInner.bottom);

        HBRUSH hbrFill = CreateSolidBrush(fillColor);
        HPEN hPenFill = CreatePen(PS_SOLID, 1, fillColor);
        hOldBr = (HBRUSH)SelectObject(hdc, hbrFill);
        hOldPen = (HPEN)SelectObject(hdc, hPenFill);

        if (indeterminate)
        {
            int segW = (std::max)(36, innerW / 3);
            int travel = innerW + segW;
            int xStart = rcInner.left + static_cast<int>(indeterminatePhase * travel) - segW;
            RoundRect(hdc, xStart, rcInner.top, xStart + segW, rcInner.bottom, innerRadius, innerRadius);
        }
        else
        {
            int fillW = static_cast<int>(static_cast<double>(innerW) * ratio + 0.5);
            if (fillW > 0)
            {
                int drawW = (std::max)(fillW, (std::min)(innerW, innerRadius));
                RoundRect(hdc, rcInner.left, rcInner.top, rcInner.left + drawW, rcInner.bottom, innerRadius, innerRadius);
            }
        }

        SelectObject(hdc, hOldPen);
        SelectObject(hdc, hOldBr);
        DeleteObject(hPenFill);
        DeleteObject(hbrFill);
        RestoreDC(hdc, savedDC);
    }

    void DrawCounts(
        HDC hdc,
        const RECT& rc,
        size_t current,
        size_t total,
        bool isActive,
        ProgressBarStyle style)
    {
        if (total == 0) return;
        double ratio = static_cast<double>(current) / static_cast<double>(total);
        Draw(hdc, rc, ratio, isActive, style, false, 0.0);
    }
}

namespace
{
    constexpr wchar_t PROGRESS_CLASS_NAME[] = L"TSCB_ModernProgressBar";
    constexpr UINT_PTR PROGRESS_TIMER_ID = 101;
    constexpr UINT WM_PROGRESS_SET_RATIO = WM_APP + 501;
    constexpr UINT WM_PROGRESS_SET_INDET = WM_APP + 502;
    constexpr UINT WM_PROGRESS_SET_ACTIVE = WM_APP + 503;

    struct ProgressBarState
    {
        ProgressBarStyle style = ProgressBarStyle::Pill;
        double ratio = 0.0;
        bool indeterminate = false;
        double phase = 0.0;
        bool isActive = false;
    };

    LRESULT CALLBACK ModernProgressBarProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        ProgressBarState* pState = reinterpret_cast<ProgressBarState*>(GetWindowLongPtrW(hWnd, GWLP_USERDATA));

        switch (uMsg)
        {
        case WM_CREATE:
        {
            CREATESTRUCTW* pcs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            ProgressBarState* st = new ProgressBarState();
            if (pcs && pcs->lpCreateParams)
            {
                st->style = *reinterpret_cast<ProgressBarStyle*>(pcs->lpCreateParams);
            }
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_TIMER:
            if (pState && wParam == PROGRESS_TIMER_ID && pState->indeterminate)
            {
                pState->phase += 0.025;
                if (pState->phase >= 1.0) pState->phase -= 1.0;
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_PROGRESS_SET_RATIO:
            if (pState)
            {
                double r = static_cast<double>(wParam) / 10000.0;
                pState->ratio = (std::max)(0.0, (std::min)(1.0, r));
                if (pState->indeterminate)
                {
                    pState->indeterminate = false;
                    KillTimer(hWnd, PROGRESS_TIMER_ID);
                }
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_PROGRESS_SET_INDET:
            if (pState)
            {
                bool indet = (wParam != 0);
                if (pState->indeterminate != indet)
                {
                    pState->indeterminate = indet;
                    if (indet)
                    {
                        pState->phase = 0.0;
                        SetTimer(hWnd, PROGRESS_TIMER_ID, 25, NULL);
                    }
                    else
                    {
                        KillTimer(hWnd, PROGRESS_TIMER_ID);
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                }
            }
            return 0;

        case WM_PROGRESS_SET_ACTIVE:
            if (pState)
            {
                pState->isActive = (wParam != 0);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;

        case WM_PAINT:
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hWnd, &ps);
            RECT rc;
            GetClientRect(hWnd, &rc);

            HDC hMemDC = CreateCompatibleDC(hdc);
            HBITMAP hBmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            HBITMAP hOldBmp = (HBITMAP)SelectObject(hMemDC, hBmp);

            HBRUSH hbrBg = CreateSolidBrush(UITheme::DarkBackground);
            FillRect(hMemDC, &rc, hbrBg);
            DeleteObject(hbrBg);

            if (pState)
            {
                ProgressBar::Draw(hMemDC, rc, pState->ratio, pState->isActive, pState->style, pState->indeterminate, pState->phase);
            }

            BitBlt(hdc, 0, 0, rc.right, rc.bottom, hMemDC, 0, 0, SRCCOPY);
            SelectObject(hMemDC, hOldBmp);
            DeleteObject(hBmp);
            DeleteDC(hMemDC);
            EndPaint(hWnd, &ps);
            return 0;
        }

        case WM_NCDESTROY:
            if (pState)
            {
                KillTimer(hWnd, PROGRESS_TIMER_ID);
                delete pState;
                SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
            }
            return 0;
        }

        return DefWindowProcW(hWnd, uMsg, wParam, lParam);
    }

    void EnsureProgressClassRegistered(HINSTANCE hInst)
    {
        static bool s_registered = false;
        if (s_registered) return;

        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = ModernProgressBarProc;
        wc.hInstance = hInst;
        wc.lpszClassName = PROGRESS_CLASS_NAME;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        RegisterClassExW(&wc);
        s_registered = true;
    }
}

HWND CreateModernProgressBar(
    HWND hParent,
    int x,
    int y,
    int width,
    int height,
    int controlId,
    ProgressBarStyle style)
{
    HINSTANCE hInst = hParent ? reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hParent, GWLP_HINSTANCE)) : GetModuleHandleW(NULL);
    EnsureProgressClassRegistered(hInst);

    return CreateWindowExW(
        0,
        PROGRESS_CLASS_NAME,
        L"",
        WS_CHILD | WS_VISIBLE,
        x, y, width, height,
        hParent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(controlId)),
        hInst,
        &style);
}

void ModernProgressBar_SetProgress(HWND hProgress, double ratio)
{
    if (!hProgress || !IsWindow(hProgress)) return;
    double clamped = (std::max)(0.0, (std::min)(1.0, ratio));
    PostMessageW(hProgress, WM_PROGRESS_SET_RATIO, static_cast<WPARAM>(clamped * 10000.0 + 0.5), 0);
}

void ModernProgressBar_SetIndeterminate(HWND hProgress, bool indeterminate)
{
    if (!hProgress || !IsWindow(hProgress)) return;
    PostMessageW(hProgress, WM_PROGRESS_SET_INDET, indeterminate ? 1 : 0, 0);
}

void ModernProgressBar_SetActive(HWND hProgress, bool isActive)
{
    if (!hProgress || !IsWindow(hProgress)) return;
    PostMessageW(hProgress, WM_PROGRESS_SET_ACTIVE, isActive ? 1 : 0, 0);
}
