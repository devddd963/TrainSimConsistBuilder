#include "CommandBar.h"
#include "CustomDropDownMenu.h"
#include "UIScaleEngine.h"
#include "../SRC/Updater.h"
#include <uxtheme.h>
#include <vsstyle.h>
#include <vector>

struct CommandItem
{
    int id;
    const wchar_t* iconGlyph;
    const wchar_t* label;
    BOOL hasChevron;
    BOOL isSeparator;
    BOOL isRightAligned;
    int fixedWidth;
    RECT rc;
    BOOL isVisible;
};

struct CommandBarState
{
    BOOL bDarkMode = TRUE;
    HFONT hFontMain = NULL;
    HFONT hFontIcons = NULL;
    HFONT hFontIconsSmall = NULL;
    int hoverIndex = -1;
    BOOL hoverInDropdown = FALSE;
    int pressedIndex = -1;
    BOOL pressedInDropdown = FALSE;
    BOOL bTrackingMouse = FALSE;
    std::vector<int> overflowIndices;
    RECT rcOverflow = { 0 };
    BOOL hoverOverflow = FALSE;
    BOOL pressedOverflow = FALSE;
};

static CommandBarState g_State;

static CommandItem g_Items[] = {
    { CMD_ACTION_NEW_CONSIST,        L"\xE710", L"New Consist",        FALSE, FALSE, FALSE, 100, {0}, TRUE },
    { CMD_ACTION_CLONE_CONSIST,      L"\xE8C8", L"Clone Consist",      FALSE, FALSE, FALSE, 105, {0}, TRUE },
    { CMD_ACTION_SAVE_CONSISTS,      L"\xE74E", L"Save Consist(s)",    TRUE,  FALSE, FALSE, 130, {0}, TRUE },
    { CMD_ACTION_REVERSE_CONSIST,    L"\xE8EC", L"Reverse Consist",    FALSE, FALSE, FALSE, 115, {0}, TRUE },
    { CMD_ACTION_DELETE_CONSISTS,    L"\xE74D", L"Delete Consist(s)",   FALSE, FALSE, FALSE, 120, {0}, TRUE },
    { CMD_ACTION_STOCK_INFO,         L"\xE946", L"Stock Info",         FALSE, FALSE, FALSE, 95,  {0}, TRUE },
    { CMD_ACTION_SHAPE_VIEWER,       L"\xE7B7", L"3D Visual Studio",   FALSE, FALSE, TRUE,  135, {0}, TRUE },
    { CMD_ACTION_TRAIN_CONFIGS,      L"\xE7C0", L"Train Configs",      FALSE, FALSE, TRUE,  115, {0}, TRUE },
    { CMD_ACTION_POOL_MANAGER,       L"\xE71D", L"Pool Manager",       FALSE, FALSE, TRUE,  105, {0}, TRUE },
    { CMD_ACTION_POOL_MUTATOR,       L"\xE790", L"Pool Mutator",       FALSE, FALSE, TRUE,  105, {0}, TRUE },
    { CMD_ACTION_BATCH_WIZARD,       L"\xE9D9", L"Batch Consists",     FALSE, FALSE, TRUE,  105, {0}, TRUE },
    { CMD_ACTION_BATCH_SOUND,        L"\xE916", L"Sound Mutator",      FALSE, FALSE, TRUE,  115, {0}, FALSE },
    { CMD_ACTION_REFRESH_CONSISTS,   L"\xE72C", L"Refresh Consists",   FALSE, FALSE, TRUE,  120, {0}, TRUE },
    { CMD_ACTION_REFRESH_STOCKS,     L"\xE777", L"Refresh Stock Library", FALSE, FALSE, TRUE, 145, {0}, TRUE },
    { CMD_ACTION_ABOUT,              L"\xE946", L"v" TSCB_VERSION_WSTR, FALSE, FALSE, TRUE,  78,  {0}, TRUE }
};

static const int g_NumItems = sizeof(g_Items) / sizeof(g_Items[0]);

static void UpdateScaledFonts(HWND hWnd)
{
    static float s_lastScale = 0.0f;
    float curScale = UIScale::GetScale();
    if (std::abs(curScale - s_lastScale) > 0.005f || !g_State.hFontMain)
    {
        s_lastScale = curScale;
        if (g_State.hFontMain) DeleteObject(g_State.hFontMain);
        if (g_State.hFontIcons) DeleteObject(g_State.hFontIcons);
        if (g_State.hFontIconsSmall) DeleteObject(g_State.hFontIconsSmall);

        g_State.hFontMain = UIScale::CreateScaledFont(hWnd, L"Segoe UI", 10, FW_NORMAL);
        g_State.hFontIcons = UIScale::CreateScaledIconFont(hWnd, 10.0f);
        g_State.hFontIconsSmall = UIScale::CreateScaledIconFont(hWnd, 7.5f);
    }
}

static int MeasureCommandIconWidth(HDC hdc, const CommandItem& item)
{
    if (!item.iconGlyph || wcslen(item.iconGlyph) == 0) return 0;
    HFONT hIconFont = (item.id == CMD_ACTION_NEW_CONSIST && g_State.hFontIconsSmall)
        ? g_State.hFontIconsSmall
        : g_State.hFontIcons;
    HGDIOBJ hOld = hIconFont ? SelectObject(hdc, hIconFont) : NULL;
    SIZE szIcon = { 0 };
    GetTextExtentPoint32W(hdc, item.iconGlyph, (int)wcslen(item.iconGlyph), &szIcon);
    if (hOld) SelectObject(hdc, hOld);
    return szIcon.cx + 2;
}

static void RecalculateItemLayout(int barWidth, int barHeight, HDC hdc = NULL, HWND hWnd = NULL)
{
    // Update global UI scale based on available width
    UIScale::Update(hWnd, barWidth, barHeight);
    UpdateScaledFonts(hWnd);

    bool releaseDC = false;
    if (!hdc)
    {
        hdc = GetDC(hWnd);
        releaseDC = true;
    }

    HFONT hOldFont = NULL;
    if (g_State.hFontMain)
    {
        hOldFont = (HFONT)SelectObject(hdc, g_State.hFontMain);
    }

    // Auto-calculate exact compact fixedWidth for each item using scaled dimensions
    for (int i = 0; i < g_NumItems; ++i)
    {
        if (!g_Items[i].isVisible)
        {
            g_Items[i].rc = { 0, 0, 0, 0 };
            continue;
        }

        SIZE sz = { 0 };
        if (g_Items[i].label && wcslen(g_Items[i].label) > 0)
        {
            GetTextExtentPoint32W(hdc, g_Items[i].label, (int)wcslen(g_Items[i].label), &sz);
        }
        int iconW = MeasureCommandIconWidth(hdc, g_Items[i]);
        int gap = (iconW > 0 && sz.cx > 0) ? UIScale::Px(5) : 0;
        int pad = UIScale::Px(6); // Dynamically scaled side padding
        int chevronW = g_Items[i].hasChevron ? UIScale::Px(20) : 0;
        int minW = pad + iconW + gap + sz.cx + pad + chevronW;
        g_Items[i].fixedWidth = minW;
    }

    if (hOldFont)
    {
        SelectObject(hdc, hOldFont);
    }
    if (releaseDC)
    {
        ReleaseDC(hWnd, hdc);
    }

    g_State.overflowIndices.clear();
    g_State.rcOverflow = { 0, 0, 0, 0 };

    // Pre-check if all visible items fit without overflow
    int totalLeftW = 0;
    int totalRightW = 0;
    for (int i = 0; i < g_NumItems; ++i)
    {
        if (!g_Items[i].isVisible) continue;
        if (g_Items[i].isRightAligned) totalRightW += g_Items[i].fixedWidth;
        else totalLeftW += g_Items[i].fixedWidth;
    }

    bool needsOverflow = (totalLeftW + UIScale::Px(4) + totalRightW > barWidth);
    int overflowBtnW = needsOverflow ? UIScale::Px(34) : 0;

    int currentLeftX = 0;
    int currentRightX = barWidth;
    int topY = 0;
    int itemHeight = barHeight;

    // Layout left-aligned items (reserving room for overflow button if needed)
    int maxLeftX = barWidth - overflowBtnW;
    for (int i = 0; i < g_NumItems; ++i)
    {
        if (!g_Items[i].isVisible)
        {
            g_Items[i].rc = { 0, 0, 0, 0 };
            continue;
        }

        if (!g_Items[i].isRightAligned)
        {
            if (needsOverflow && currentLeftX + g_Items[i].fixedWidth > maxLeftX)
            {
                g_Items[i].rc = { 0, 0, 0, 0 };
                g_State.overflowIndices.push_back(i);
                continue;
            }
            g_Items[i].rc.left = currentLeftX;
            g_Items[i].rc.right = currentLeftX + g_Items[i].fixedWidth;
            g_Items[i].rc.top = topY;
            g_Items[i].rc.bottom = topY + itemHeight;

            currentLeftX += g_Items[i].fixedWidth;
        }
    }

    // Zero-overlap collision barrier: leave room for the overflow [•••] button right before the right group
    int leftBoundary = currentLeftX + UIScale::Px(4) + overflowBtnW;

    // Layout right-aligned items from right edge inward (in reverse order)
    std::vector<int> rightOverflow;
    for (int i = g_NumItems - 1; i >= 0; --i)
    {
        if (!g_Items[i].isVisible)
        {
            g_Items[i].rc = { 0, 0, 0, 0 };
            continue;
        }

        if (g_Items[i].isRightAligned)
        {
            int itemW = g_Items[i].fixedWidth;
            int rightX = currentRightX;
            int leftX = rightX - itemW;

            // Prevent collision / overlap under tight window widths -> move to overflow dropdown
            if (leftX < leftBoundary)
            {
                g_Items[i].rc = { 0, 0, 0, 0 };
                rightOverflow.push_back(i);
                continue;
            }

            g_Items[i].rc.right = rightX;
            g_Items[i].rc.left = leftX;
            g_Items[i].rc.top = topY;
            g_Items[i].rc.bottom = topY + itemHeight;

            currentRightX -= itemW;
        }
    }

    // Append overflowed right items in natural left-to-right order
    for (auto it = rightOverflow.rbegin(); it != rightOverflow.rend(); ++it)
    {
        g_State.overflowIndices.push_back(*it);
    }
    if (!g_State.overflowIndices.empty())
    {
        // Place [•••] directly to the left of the innermost visible right button (e.g. before Train Configs)
        g_State.rcOverflow = { currentRightX - overflowBtnW, topY, currentRightX, topY + itemHeight };
    }
    else
    {
        g_State.rcOverflow = { 0, 0, 0, 0 };
    }
}

static int HitTestCommandItem(int x, int y)
{
    POINT pt = { x, y };
    for (int i = 0; i < g_NumItems; ++i)
    {
        if (!g_Items[i].isVisible) continue;
        if (PtInRect(&g_Items[i].rc, pt))
        {
            return i;
        }
    }
    return -1;
}

static LRESULT CALLBACK CommandBarProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CREATE:
    {
        RECT rc;
        GetClientRect(hWnd, &rc);
        HDC hdc = GetDC(hWnd);
        RecalculateItemLayout(rc.right - rc.left, rc.bottom - rc.top, hdc, hWnd);
        ReleaseDC(hWnd, hdc);
    }
    break;

    case WM_MOUSEMOVE:
    {
        int x = LOWORD(lParam);
        int y = HIWORD(lParam);

        if (!g_State.bTrackingMouse)
        {
            TRACKMOUSEEVENT tme = { 0 };
            tme.cbSize = sizeof(TRACKMOUSEEVENT);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hWnd;
            TrackMouseEvent(&tme);
            g_State.bTrackingMouse = TRUE;
        }

        POINT pt = { x, y };
        BOOL hitOv = (!g_State.overflowIndices.empty() && PtInRect(&g_State.rcOverflow, pt));
        int hit = hitOv ? -1 : HitTestCommandItem(x, y);
        BOOL inDropdown = FALSE;
        if (hit != -1 && g_Items[hit].hasChevron)
        {
            int chevronW = UIScale::Px(20);
            if (x >= g_Items[hit].rc.right - chevronW)
            {
                inDropdown = TRUE;
            }
        }

        if (hit != g_State.hoverIndex || inDropdown != g_State.hoverInDropdown || hitOv != g_State.hoverOverflow)
        {
            g_State.hoverIndex = hit;
            g_State.hoverInDropdown = inDropdown;
            g_State.hoverOverflow = hitOv;
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
    break;

    case WM_MOUSELEAVE:
    {
        g_State.bTrackingMouse = FALSE;
        if (g_State.hoverIndex != -1 || g_State.pressedIndex != -1 || g_State.hoverOverflow || g_State.pressedOverflow)
        {
            g_State.hoverIndex = -1;
            g_State.hoverInDropdown = FALSE;
            g_State.pressedIndex = -1;
            g_State.pressedInDropdown = FALSE;
            g_State.hoverOverflow = FALSE;
            g_State.pressedOverflow = FALSE;
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
    break;

    case WM_LBUTTONDOWN:
    {
        int x = LOWORD(lParam);
        int y = HIWORD(lParam);
        POINT pt = { x, y };

        if (!g_State.overflowIndices.empty() && PtInRect(&g_State.rcOverflow, pt))
        {
            g_State.pressedOverflow = TRUE;
            g_State.pressedIndex = -1;
            SetCapture(hWnd);
            InvalidateRect(hWnd, NULL, FALSE);
            break;
        }

        int hit = HitTestCommandItem(x, y);
        if (hit != -1)
        {
            g_State.pressedIndex = hit;
            g_State.pressedOverflow = FALSE;
            g_State.pressedInDropdown = FALSE;
            if (g_Items[hit].hasChevron && x >= g_Items[hit].rc.right - UIScale::Px(20))
            {
                g_State.pressedInDropdown = TRUE;
            }
            SetCapture(hWnd);
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
    break;

    case WM_LBUTTONUP:
    {
        if (GetCapture() == hWnd)
        {
            ReleaseCapture();
        }

        int x = LOWORD(lParam);
        int y = HIWORD(lParam);
        POINT pt = { x, y };

        BOOL wasOverflow = g_State.pressedOverflow;
        BOOL hitOv = (!g_State.overflowIndices.empty() && PtInRect(&g_State.rcOverflow, pt));

        int hit = hitOv ? -1 : HitTestCommandItem(x, y);
        int clicked = g_State.pressedIndex;
        BOOL wasInDropdown = g_State.pressedInDropdown;
        g_State.pressedIndex = -1;
        g_State.pressedInDropdown = FALSE;
        g_State.pressedOverflow = FALSE;

        InvalidateRect(hWnd, NULL, FALSE);

        if (wasOverflow && hitOv && !g_State.overflowIndices.empty())
        {
            std::vector<DropDownItem> menuItems;
            menuItems.reserve(g_State.overflowIndices.size());
            for (int idx : g_State.overflowIndices)
            {
                const auto& it = g_Items[idx];
                menuItems.push_back(DropDownItem::Action(
                    it.id,
                    it.iconGlyph ? it.iconGlyph : L"",
                    it.label ? it.label : L""
                ));
            }
            RECT rcAnchor = g_State.rcOverflow;
            HWND hMainWnd = GetParent(hWnd);
            MapWindowPoints(hWnd, hMainWnd, (LPPOINT)&rcAnchor, 2);
            int selId = CustomDropDownMenu::ShowSingleSelect(hMainWnd, rcAnchor, menuItems, -1, 210);
            if (selId > 0)
            {
                SendMessage(hMainWnd, WM_COMMANDBAR_ACTION, selId, 0);
            }
        }
        else if (clicked != -1 && clicked == hit)
        {
            HWND hMainWnd = GetParent(hWnd);
            SendMessage(hMainWnd, WM_COMMANDBAR_ACTION, g_Items[clicked].id, wasInDropdown ? 1 : 0);
        }
    }
    break;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rcClient;
        GetClientRect(hWnd, &rcClient);

        // Double buffer DC
        HDC hmemDC = CreateCompatibleDC(hdc);
        HBITMAP hbm = CreateCompatibleBitmap(hdc, rcClient.right, rcClient.bottom);
        HBITMAP holdBm = (HBITMAP)SelectObject(hmemDC, hbm);

        // 1. Fill background (matches header background)
        COLORREF bgBar = RGB(32, 32, 32);
        COLORREF lineCol = RGB(48, 48, 48);
        HBRUSH hbrBg = CreateSolidBrush(bgBar);
        FillRect(hmemDC, &rcClient, hbrBg);
        DeleteObject(hbrBg);

        // 2. Draw Command Items
        for (int i = 0; i < g_NumItems; ++i)
        {
            if (!g_Items[i].isVisible) continue;
            RECT rcCell = g_Items[i].rc;
            if (IsRectEmpty(&rcCell)) continue;

            RECT rcLeftHighlight = rcCell;
            RECT rcRightHighlight = rcCell;
            if (g_Items[i].hasChevron)
            {
                rcLeftHighlight.right -= UIScale::Px(20);
                rcRightHighlight.left = rcLeftHighlight.right;
            }

            COLORREF leftBgColor = CLR_INVALID;
            COLORREF rightBgColor = CLR_INVALID;

            if (i == g_State.pressedIndex)
            {
                if (g_Items[i].hasChevron)
                {
                    if (g_State.pressedInDropdown)
                    {
                        leftBgColor = RGB(45, 45, 45);
                        rightBgColor = RGB(60, 60, 60);
                    }
                    else
                    {
                        leftBgColor = RGB(55, 55, 55);
                        rightBgColor = RGB(55, 55, 55);
                    }
                }
                else
                {
                    leftBgColor = RGB(55, 55, 55);
                }
            }
            else if (i == g_State.hoverIndex)
            {
                if (g_Items[i].hasChevron)
                {
                    leftBgColor = RGB(45, 45, 45);
                    if (g_State.hoverInDropdown)
                    {
                        rightBgColor = RGB(55, 55, 55);
                    }
                    else
                    {
                        rightBgColor = RGB(45, 45, 45);
                    }
                }
                else
                {
                    leftBgColor = RGB(45, 45, 45);
                }
            }

            if (leftBgColor != CLR_INVALID)
            {
                HBRUSH hbrLeft = CreateSolidBrush(leftBgColor);
                FillRect(hmemDC, &rcLeftHighlight, hbrLeft);
                DeleteObject(hbrLeft);
            }
            if (g_Items[i].hasChevron && rightBgColor != CLR_INVALID)
            {
                HBRUSH hbrRight = CreateSolidBrush(rightBgColor);
                FillRect(hmemDC, &rcRightHighlight, hbrRight);
                DeleteObject(hbrRight);
            }

            // Divider between Left and Right zones for split button (full vertical height)
            if (g_Items[i].hasChevron)
            {
                HPEN hDivPen = CreatePen(PS_SOLID, 1, RGB(60, 60, 60));
                HPEN hOldDivPen = (HPEN)SelectObject(hmemDC, hDivPen);
                MoveToEx(hmemDC, rcRightHighlight.left, 0, NULL);
                LineTo(hmemDC, rcRightHighlight.left, rcClient.bottom);
                SelectObject(hmemDC, hOldDivPen);
                DeleteObject(hDivPen);

                int arrowX = (rcRightHighlight.left + rcRightHighlight.right) / 2;
                int arrowY = (rcCell.top + rcCell.bottom) / 2;

                COLORREF arrowColor = (i == g_State.hoverIndex || i == g_State.pressedIndex) ?
                    RGB(220, 220, 220) : RGB(160, 160, 160);

                HPEN hArrowPen = CreatePen(PS_SOLID, 1, arrowColor);
                HPEN hOldArrowPen = (HPEN)SelectObject(hmemDC, hArrowPen);
                HBRUSH hArrowBrush = CreateSolidBrush(arrowColor);
                HBRUSH hOldArrowBrush = (HBRUSH)SelectObject(hmemDC, hArrowBrush);

                POINT pts[3];
                pts[0] = { arrowX, arrowY + 2 };
                pts[1] = { arrowX - 3, arrowY - 2 };
                pts[2] = { arrowX + 3, arrowY - 2 };
                Polygon(hmemDC, pts, 3);

                SelectObject(hmemDC, hOldArrowPen);
                DeleteObject(hArrowPen);
                SelectObject(hmemDC, hOldArrowBrush);
                DeleteObject(hArrowBrush);
            }

            // Vertical separator line between cells (full vertical height)
            HPEN hCellSep = CreatePen(PS_SOLID, 1, lineCol);
            HPEN hOldCellSep = (HPEN)SelectObject(hmemDC, hCellSep);
            if (g_Items[i].isRightAligned)
            {
                // Left border for right-aligned items
                MoveToEx(hmemDC, rcCell.left, 0, NULL);
                LineTo(hmemDC, rcCell.left, rcClient.bottom);
            }
            else
            {
                // Right border for left-aligned items
                MoveToEx(hmemDC, rcCell.right - 1, 0, NULL);
                LineTo(hmemDC, rcCell.right - 1, rcClient.bottom);
            }
            SelectObject(hmemDC, hOldCellSep);
            DeleteObject(hCellSep);

            COLORREF textColor = (i == g_State.hoverIndex || i == g_State.pressedIndex) ?
                RGB(255, 255, 255) : RGB(200, 200, 200);

            SetBkMode(hmemDC, TRANSPARENT);
            SetTextColor(hmemDC, textColor);

            // Measure text for proper centering
            SIZE szText = { 0 };
            if (g_Items[i].label && wcslen(g_Items[i].label) > 0)
            {
                SelectObject(hmemDC, g_State.hFontMain ? g_State.hFontMain : GetStockObject(DEFAULT_GUI_FONT));
                GetTextExtentPoint32W(hmemDC, g_Items[i].label, (int)wcslen(g_Items[i].label), &szText);
            }

            int iconW = MeasureCommandIconWidth(hmemDC, g_Items[i]);
            int gap = (iconW > 0 && szText.cx > 0) ? UIScale::Px(5) : 0;
            int totalContentW = iconW + gap + szText.cx;

            RECT rcTarget = rcLeftHighlight;
            int startX = rcTarget.left + (rcTarget.right - rcTarget.left - totalContentW) / 2;
            if (startX < rcTarget.left + 2) startX = rcTarget.left + 2;

            // Draw Icon
            if (iconW > 0)
            {
                RECT rcIcon = { startX, rcTarget.top, startX + iconW, rcTarget.bottom };
                HFONT hIconFontToUse = g_State.hFontIcons;
                if (g_Items[i].id == CMD_ACTION_NEW_CONSIST)
                {
                    hIconFontToUse = g_State.hFontIconsSmall;
                }

                SelectObject(hmemDC, hIconFontToUse ? hIconFontToUse : GetStockObject(DEFAULT_GUI_FONT));
                DrawTextW(hmemDC, g_Items[i].iconGlyph, -1, &rcIcon, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_NOCLIP);
            }

            // Draw Text Label
            if (szText.cx > 0)
            {
                RECT rcText = { startX + iconW + gap, rcTarget.top, rcTarget.right - 2, rcTarget.bottom };
                SelectObject(hmemDC, g_State.hFontMain ? g_State.hFontMain : GetStockObject(DEFAULT_GUI_FONT));
                DrawTextW(hmemDC, g_Items[i].label, -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }

        // 2b. Draw Overflow [•••] Button if any items didn't fit
        if (!g_State.overflowIndices.empty() && !IsRectEmpty(&g_State.rcOverflow))
        {
            RECT rcOv = g_State.rcOverflow;
            if (g_State.pressedOverflow || g_State.hoverOverflow)
            {
                HBRUSH hbrOv = CreateSolidBrush(g_State.pressedOverflow ? RGB(55, 55, 55) : RGB(45, 45, 45));
                FillRect(hmemDC, &rcOv, hbrOv);
                DeleteObject(hbrOv);
            }

            HPEN hOvSep = CreatePen(PS_SOLID, 1, lineCol);
            HPEN hOldOvSep = (HPEN)SelectObject(hmemDC, hOvSep);
            MoveToEx(hmemDC, rcOv.left, 0, NULL);
            LineTo(hmemDC, rcOv.left, rcClient.bottom);
            SelectObject(hmemDC, hOldOvSep);
            DeleteObject(hOvSep);

            SetBkMode(hmemDC, TRANSPARENT);
            SetTextColor(hmemDC, (g_State.hoverOverflow || g_State.pressedOverflow) ? RGB(255, 255, 255) : RGB(200, 200, 200));
            SelectObject(hmemDC, g_State.hFontIcons ? g_State.hFontIcons : GetStockObject(DEFAULT_GUI_FONT));
            DrawTextW(hmemDC, L"\xE712", -1, &rcOv, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        // 3. Draw bottom separator line
        HPEN hPenLine = CreatePen(PS_SOLID, 1, lineCol);
        HPEN hOldPen = (HPEN)SelectObject(hmemDC, hPenLine);

        MoveToEx(hmemDC, 0, rcClient.bottom - 1, NULL);
        LineTo(hmemDC, rcClient.right, rcClient.bottom - 1);

        SelectObject(hmemDC, hOldPen);
        DeleteObject(hPenLine);

        // 1px App-Drawn Perimeter Border (Left & Right) when windowed
        HWND hMainWnd = GetParent(hWnd);
        if (!IsZoomed(hMainWnd))
        {
            COLORREF clrBorder = RGB(78, 32, 38);
            HPEN hPenBorder = CreatePen(PS_SOLID, 1, clrBorder);
            HPEN hOldBorder = (HPEN)SelectObject(hmemDC, hPenBorder);

            MoveToEx(hmemDC, 0, 0, NULL);
            LineTo(hmemDC, 0, rcClient.bottom);
            MoveToEx(hmemDC, rcClient.right - 1, 0, NULL);
            LineTo(hmemDC, rcClient.right - 1, rcClient.bottom);

            SelectObject(hmemDC, hOldBorder);
            DeleteObject(hPenBorder);
        }

        BitBlt(hdc, 0, 0, rcClient.right, rcClient.bottom, hmemDC, 0, 0, SRCCOPY);

        SelectObject(hmemDC, holdBm);
        DeleteObject(hbm);
        DeleteDC(hmemDC);

        EndPaint(hWnd, &ps);
        return 0;
    }
    break;

    case WM_SIZE:
    {
        int width = LOWORD(lParam);
        int height = HIWORD(lParam);
        RecalculateItemLayout(width, height, NULL, hWnd);
        InvalidateRect(hWnd, NULL, TRUE);
    }
    break;

    case WM_DESTROY:
        if (g_State.hFontMain) DeleteObject(g_State.hFontMain);
        if (g_State.hFontIcons) DeleteObject(g_State.hFontIcons);
        if (g_State.hFontIconsSmall) DeleteObject(g_State.hFontIconsSmall);
        break;

    default:
        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }
    return 0;
}

BOOL RegisterCommandBarClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex = { 0 };
    wcex.cbSize = sizeof(WNDCLASSEX);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = CommandBarProc;
    wcex.hInstance = hInstance;
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wcex.lpszClassName = L"CommandBarClass";

    return RegisterClassExW(&wcex) != 0;
}

HWND CreateCommandBar(HWND hParent, HINSTANCE hInstance, int x, int y, int width, int height, UINT_PTR controlId)
{
    RegisterCommandBarClass(hInstance);

    static wchar_t s_aboutLabel[32] = { 0 };
    if (s_aboutLabel[0] == 0)
    {
        swprintf_s(s_aboutLabel, L"v%ls", Updater::GetCurrentVersion().c_str());
        for (int i = 0; i < g_NumItems; ++i)
        {
            if (g_Items[i].id == CMD_ACTION_ABOUT)
            {
                g_Items[i].label = s_aboutLabel;
                break;
            }
        }
    }

    HWND hBar = CreateWindowExW(
        0, L"CommandBarClass", L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        x, y, width, height,
        hParent, (HMENU)controlId, hInstance, NULL
    );

    return hBar;
}

void CommandBar_SetDarkMode(HWND hCommandBar, BOOL bDarkMode)
{
    g_State.bDarkMode = bDarkMode;
    InvalidateRect(hCommandBar, NULL, TRUE);
}

void CommandBar_SetButtonText(HWND hCommandBar, int actionId, const wchar_t* newLabel, int newWidth)
{
    for (int i = 0; i < g_NumItems; ++i)
    {
        if (g_Items[i].id == actionId)
        {
            g_Items[i].label = newLabel;
            if (newWidth > 0)
            {
                g_Items[i].fixedWidth = newWidth;
            }
            if (hCommandBar && IsWindow(hCommandBar))
            {
                RECT rc;
                GetClientRect(hCommandBar, &rc);
                RecalculateItemLayout(rc.right - rc.left, rc.bottom - rc.top);
                InvalidateRect(hCommandBar, NULL, TRUE);
            }
            break;
        }
    }
}

RECT CommandBar_GetButtonRect(HWND hCommandBar, int actionId)
{
    RECT rc = { 0 };
    for (int i = 0; i < g_NumItems; ++i)
    {
        if (g_Items[i].id == actionId)
        {
            rc = g_Items[i].rc;
            break;
        }
    }
    return rc;
}

void CommandBar_SetButtonVisible(HWND hCommandBar, int actionId, BOOL bVisible)
{
    for (int i = 0; i < g_NumItems; ++i)
    {
        if (g_Items[i].id == actionId)
        {
            if (g_Items[i].isVisible != bVisible)
            {
                g_Items[i].isVisible = bVisible;
                if (hCommandBar && IsWindow(hCommandBar))
                {
                    RECT rc;
                    GetClientRect(hCommandBar, &rc);
                    HDC hdc = GetDC(hCommandBar);
                    RecalculateItemLayout(rc.right - rc.left, rc.bottom - rc.top, hdc);
                    ReleaseDC(hCommandBar, hdc);
                    InvalidateRect(hCommandBar, NULL, FALSE);
                }
            }
            break;
        }
    }
}

void CommandBar_SetTabMode(HWND hCommandBar, int activeTab)
{
    for (int i = 0; i < g_NumItems; ++i)
    {
        int id = g_Items[i].id;
        if (activeTab == 2) // Sound Studio Tab (Tab 3 in UI)
        {
            if (id == CMD_ACTION_NEW_CONSIST ||
                id == CMD_ACTION_CLONE_CONSIST ||
                id == CMD_ACTION_REVERSE_CONSIST ||
                id == CMD_ACTION_DELETE_CONSISTS ||
                id == CMD_ACTION_TRAIN_CONFIGS ||
                id == CMD_ACTION_POOL_MANAGER ||
                id == CMD_ACTION_POOL_MUTATOR ||
                id == CMD_ACTION_BATCH_WIZARD ||
                id == CMD_ACTION_REFRESH_CONSISTS)
            {
                g_Items[i].isVisible = FALSE;
            }
            else
            {
                if (id == CMD_ACTION_BATCH_SOUND)
                {
                    g_Items[i].label = L"Sound Mutator";
                }
                g_Items[i].isVisible = TRUE; // Shows Save Changes, Sound Mutator, Stock Info, 3D Visual Studio, Refresh Stocks, About
            }
        }
        else // Main Consists (Tab 0) and Activity Consists (Tab 1)
        {
            if (id == CMD_ACTION_BATCH_SOUND)
            {
                g_Items[i].label = L"Sound Mutator";
                g_Items[i].isVisible = FALSE; // Hidden on main and activity consist tabs
            }
            else
            {
                g_Items[i].isVisible = TRUE;
            }
        }
    }

    if (hCommandBar && IsWindow(hCommandBar))
    {
        RECT rc;
        GetClientRect(hCommandBar, &rc);
        HDC hdc = GetDC(hCommandBar);
        RecalculateItemLayout(rc.right - rc.left, rc.bottom - rc.top, hdc);
        ReleaseDC(hCommandBar, hdc);
        InvalidateRect(hCommandBar, NULL, FALSE);
    }
}

