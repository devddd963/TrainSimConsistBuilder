#include "AppSettingsWindow.h"
#include "ModernWindowDialogue.h"
#include "ModernMessageBox.h"
#include "UITheme.h"
#include "../SRC/DatabaseManager.h"
#include <windowsx.h>
#include <string>
#include <vector>

extern void ApplyAllCustomColumnVisibilities();

struct ColumnOption
{
    std::wstring dbKey;
    std::wstring label;
    bool isLocked = false;
    bool isChecked = true;
    RECT rcItem = { 0 };
    RECT rcBox = { 0 };
};

struct ColumnGroup
{
    std::wstring groupTitle;
    std::wstring groupDesc;
    const wchar_t* iconGlyph = L"\xE71D";
    std::vector<ColumnOption> options;
    RECT rcGroup = { 0 };
    int calculatedHeight = 0;
};

struct AppSettingsLocalData
{
    std::vector<ColumnGroup> groups;
    bool isDirty = false;
    POINT lastMousePt = { -1, -1 };
    int hoveredGroupIdx = -1;
    int hoveredOptionIdx = -1;
};

static HWND g_hAppSettingsDlg = NULL;

static void LoadAllSettingsFromDb(AppSettingsLocalData* pData)
{
    pData->groups.clear();

    // Group 1: Consist Manager Columns
    {
        ColumnGroup g;
        g.groupTitle = L"Consist Manager Columns";
        g.groupDesc = L"Select visible columns in the main Consist Manager table:";
        g.iconGlyph = L"\xE7C3"; // List icon
        g.options.push_back({ L"ColVis_Consist_Name", L"Name (.con file) (Always Visible)", true, true });
        g.options.push_back({ L"ColVis_Consist_Units", L"Units count", false, DatabaseManager::GetSettingInt(L"ColVis_Consist_Units", 1) != 0 });
        g.options.push_back({ L"ColVis_Consist_Status", L"Status (Healthy / Broken)", false, DatabaseManager::GetSettingInt(L"ColVis_Consist_Status", 1) != 0 });
        g.options.push_back({ L"ColVis_Consist_Modified", L"Modified Date / Time", false, DatabaseManager::GetSettingInt(L"ColVis_Consist_Modified", 1) != 0 });
        pData->groups.push_back(g);
    }

    // Group 2: Stock Library Columns
    {
        ColumnGroup g;
        g.groupTitle = L"Stock Library Columns (Decks 1, 2, 3)";
        g.groupDesc = L"Configure default columns displayed across all Rolling Stock Library decks:";
        g.iconGlyph = L"\xE8D7"; // Asset/Library icon
        g.options.push_back({ L"ColVis_Stock_Name", L"Name (Always Visible)", true, true });
        g.options.push_back({ L"ColVis_Stock_Type", L"Type (Engine / Wagon)", false, DatabaseManager::GetSettingInt(L"ColVis_Stock_Type", 1) != 0 });
        g.options.push_back({ L"ColVis_Stock_Folder", L"Folder", false, DatabaseManager::GetSettingInt(L"ColVis_Stock_Folder", 1) != 0 });
        g.options.push_back({ L"ColVis_Stock_Status", L"Status", false, DatabaseManager::GetSettingInt(L"ColVis_Stock_Status", 1) != 0 });
        pData->groups.push_back(g);
    }

    // Group 3: Consist Units Table (Studio Grid View)
    {
        ColumnGroup g;
        g.groupTitle = L"Consist Units Table (Studio Grid View)";
        g.groupDesc = L"Columns displayed in the Consist Editor tabular grid:";
        g.iconGlyph = L"\xE80A"; // Grid icon
        g.options.push_back({ L"ColVis_Studio_No", L"No. (#) (Always Visible)", true, true });
        g.options.push_back({ L"ColVis_Studio_Name", L"Name (Always Visible)", true, true });
        g.options.push_back({ L"ColVis_Studio_Type", L"Type (Engine / Wagon)", false, DatabaseManager::GetSettingInt(L"ColVis_Studio_Type", 1) != 0 });
        g.options.push_back({ L"ColVis_Studio_Status", L"Status (Healthy / Missing / Broken)", false, DatabaseManager::GetSettingInt(L"ColVis_Studio_Status", 1) != 0 });
        g.options.push_back({ L"ColVis_Studio_Orient", L"Flip / Orientation", false, DatabaseManager::GetSettingInt(L"ColVis_Studio_Orient", 1) != 0 });
        g.options.push_back({ L"ColVis_Studio_Folder", L"Folder", false, DatabaseManager::GetSettingInt(L"ColVis_Studio_Folder", 1) != 0 });
        pData->groups.push_back(g);
    }

    // Group 4: Consist Units Table (Classic View)
    {
        ColumnGroup g;
        g.groupTitle = L"Consist Units Table (Classic View)";
        g.groupDesc = L"Columns displayed when viewing consist units in Classic List mode:";
        g.iconGlyph = L"\xE8B7"; // View mode icon
        g.options.push_back({ L"ColVis_Classic_No", L"No. (Always Visible)", true, true });
        g.options.push_back({ L"ColVis_Classic_Name", L"Name (Always Visible)", true, true });
        g.options.push_back({ L"ColVis_Classic_Type", L"Type (Engine / Wagon)", false, DatabaseManager::GetSettingInt(L"ColVis_Classic_Type", 1) != 0 });
        g.options.push_back({ L"ColVis_Classic_Status", L"Status (Healthy / Missing / Broken)", false, DatabaseManager::GetSettingInt(L"ColVis_Classic_Status", 1) != 0 });
        g.options.push_back({ L"ColVis_Classic_Orient", L"Flip / Orientation", false, DatabaseManager::GetSettingInt(L"ColVis_Classic_Orient", 1) != 0 });
        g.options.push_back({ L"ColVis_Classic_Folder", L"Folder", false, DatabaseManager::GetSettingInt(L"ColVis_Classic_Folder", 1) != 0 });
        pData->groups.push_back(g);
    }

    // Group 5: Sound Studio
    {
        ColumnGroup g;
        g.groupTitle = L"Sound Studio Audio Tracks";
        g.groupDesc = L"Columns displayed in the Sound & Audio Inspector tables:";
        g.iconGlyph = L"\xE767"; // Volume / Sound icon
        g.options.push_back({ L"ColVis_Sound_Index", L"Index (#) (Always Visible)", true, true });
        g.options.push_back({ L"ColVis_Sound_Folder", L"Folder / Subdirectory", false, DatabaseManager::GetSettingInt(L"ColVis_Sound_Folder", 1) != 0 });
        g.options.push_back({ L"ColVis_Sound_Path", L"Relative Path", false, DatabaseManager::GetSettingInt(L"ColVis_Sound_Path", 1) != 0 });
        pData->groups.push_back(g);
    }

    pData->isDirty = false;
}

static void SaveAllSettingsToDb(AppSettingsLocalData* pData)
{
    for (const auto& g : pData->groups)
    {
        for (const auto& opt : g.options)
        {
            if (!opt.isLocked && !opt.dbKey.empty())
            {
                DatabaseManager::SetSettingInt(opt.dbKey, opt.isChecked ? 1 : 0);
            }
        }
    }
    pData->isDirty = false;
    ApplyAllCustomColumnVisibilities();
}

static void ResetSettingsToDefault(AppSettingsLocalData* pData)
{
    for (auto& g : pData->groups)
    {
        for (auto& opt : g.options)
        {
            opt.isChecked = true;
        }
    }
    pData->isDirty = true;
}

static int CalculateSettingsHeight(int viewWidth, ModernWindowHostState* pHost)
{
    AppSettingsLocalData* pData = (AppSettingsLocalData*)pHost->config.userData;
    if (!pData) return 0;

    int dpi = GetDpiForSystem();
    int headerH = MulDiv(32, dpi, 96);
    int descH = MulDiv(22, dpi, 96);
    int itemH = MulDiv(26, dpi, 96);
    int cardPadY = MulDiv(14, dpi, 96);
    int cardMarginY = MulDiv(12, dpi, 96);

    int totalY = MulDiv(14, dpi, 96);

    for (auto& g : pData->groups)
    {
        int cardH = headerH + descH + ((int)g.options.size() * itemH) + cardPadY;
        g.calculatedHeight = cardH;
        totalY += cardH + cardMarginY;
    }

    return totalY + MulDiv(20, dpi, 96);
}

static void PaintSettingsContent(HDC hdc, const RECT& rcView, int scrollOffsetY, ModernWindowHostState* pHost)
{
    AppSettingsLocalData* pData = (AppSettingsLocalData*)pHost->config.userData;
    if (!pData) return;

    int dpi = GetDpiForSystem();
    int padX = MulDiv(18, dpi, 96);
    int curY = rcView.top + MulDiv(14, dpi, 96) - scrollOffsetY;
    int cardMarginY = MulDiv(12, dpi, 96);
    int cardW = rcView.right - rcView.left - padX * 2;

    int headerH = MulDiv(30, dpi, 96);
    int descH = MulDiv(22, dpi, 96);
    int itemH = MulDiv(26, dpi, 96);
    int boxSz = MulDiv(16, dpi, 96);

    for (size_t gIdx = 0; gIdx < pData->groups.size(); ++gIdx)
    {
        auto& g = pData->groups[gIdx];
        int cardH = g.calculatedHeight > 0 ? g.calculatedHeight : (headerH + descH + ((int)g.options.size() * itemH) + MulDiv(14, dpi, 96));
        RECT rcCard = { padX, curY, padX + cardW, curY + cardH };
        g.rcGroup = rcCard;

        // Skip painting if completely outside view
        if (rcCard.bottom >= rcView.top && rcCard.top <= rcView.bottom)
        {
            // 1. Card Surface (identical to StockInfoDlg)
            HBRUSH hbrCard = CreateSolidBrush(ModernWindowTheme::CardBackground);
            HPEN hPenBorder = CreatePen(PS_SOLID, 1, ModernWindowTheme::CardBorder);
            HBRUSH hOldB = (HBRUSH)SelectObject(hdc, hbrCard);
            HPEN hOldP = (HPEN)SelectObject(hdc, hPenBorder);
            RoundRect(hdc, rcCard.left, rcCard.top, rcCard.right, rcCard.bottom, 8, 8);
            SelectObject(hdc, hOldB);
            SelectObject(hdc, hOldP);
            DeleteObject(hbrCard);
            DeleteObject(hPenBorder);

            // 2. Card Header
            RECT rcHeader = { rcCard.left + 1, rcCard.top + 1, rcCard.right - 1, rcCard.top + headerH };
            HBRUSH hbrHeader = CreateSolidBrush(ModernWindowTheme::CardHeaderBg);
            FillRect(hdc, &rcHeader, hbrHeader);
            DeleteObject(hbrHeader);

            HPEN hPenLine = CreatePen(PS_SOLID, 1, ModernWindowTheme::CardBorder);
            HPEN hOldP2 = (HPEN)SelectObject(hdc, hPenLine);
            MoveToEx(hdc, rcCard.left, rcCard.top + headerH, NULL);
            LineTo(hdc, rcCard.right, rcCard.top + headerH);
            SelectObject(hdc, hOldP2);
            DeleteObject(hPenLine);

            int headerPadX = MulDiv(12, dpi, 96);
            if (pHost->hFontIconSmall && g.iconGlyph)
            {
                HFONT hOldF = (HFONT)SelectObject(hdc, pHost->hFontIconSmall);
                SetTextColor(hdc, ModernWindowTheme::AccentBlue);
                RECT rcIcon = { rcHeader.left + headerPadX, rcHeader.top, rcHeader.left + headerPadX + 20, rcHeader.bottom };
                DrawTextW(hdc, g.iconGlyph, -1, &rcIcon, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                SelectObject(hdc, hOldF);
            }
            if (pHost->hFontCardTitle)
            {
                HFONT hOldF = (HFONT)SelectObject(hdc, pHost->hFontCardTitle);
                SetTextColor(hdc, ModernWindowTheme::TextPrimary);
                RECT rcTitle = { rcHeader.left + headerPadX + 24, rcHeader.top, rcHeader.right - headerPadX, rcHeader.bottom };
                DrawTextW(hdc, g.groupTitle.c_str(), -1, &rcTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(hdc, hOldF);
            }

            // 3. Group Description
            int contentY = rcCard.top + headerH + MulDiv(4, dpi, 96);
            if (pHost->hFontSubTitle)
            {
                HFONT hOldF = (HFONT)SelectObject(hdc, pHost->hFontSubTitle);
                SetTextColor(hdc, ModernWindowTheme::TextSecondary);
                RECT rcDesc = { rcCard.left + headerPadX + 4, contentY, rcCard.right - headerPadX, contentY + descH };
                DrawTextW(hdc, g.groupDesc.c_str(), -1, &rcDesc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(hdc, hOldF);
            }
            contentY += descH + MulDiv(2, dpi, 96);

            // 4. Checkbox Options
            for (size_t oIdx = 0; oIdx < g.options.size(); ++oIdx)
            {
                auto& opt = g.options[oIdx];
                RECT rcRow = { rcCard.left + 4, contentY, rcCard.right - 4, contentY + itemH };
                opt.rcItem = rcRow;

                bool isHover = ((int)gIdx == pData->hoveredGroupIdx && (int)oIdx == pData->hoveredOptionIdx);

                if (isHover && !opt.isLocked)
                {
                    HBRUSH hbrRowHov = CreateSolidBrush(RGB(38, 38, 42));
                    FillRect(hdc, &rcRow, hbrRowHov);
                    DeleteObject(hbrRowHov);
                }

                // Checkbox rect
                int boxY = contentY + (itemH - boxSz) / 2;
                RECT rcBox = { rcCard.left + headerPadX + 4, boxY, rcCard.left + headerPadX + 4 + boxSz, boxY + boxSz };
                opt.rcBox = rcBox;

                // Draw modern checkbox matching CustomListControl
                COLORREF accent = opt.isLocked ? RGB(0, 80, 145) : UITheme::ChkAccentBlue;
                UITheme::DrawCheckbox(hdc, rcBox, opt.isChecked, isHover && !opt.isLocked, false, accent);

                // Label Text
                if (pHost->hFontMain)
                {
                    HFONT hOldF = (HFONT)SelectObject(hdc, pHost->hFontMain);
                    SetTextColor(hdc, opt.isLocked ? ModernWindowTheme::TextMuted : (isHover ? RGB(255, 255, 255) : ModernWindowTheme::TextPrimary));
                    RECT rcLabel = { rcBox.right + MulDiv(10, dpi, 96), contentY, rcRow.right - 8, contentY + itemH };
                    DrawTextW(hdc, opt.label.c_str(), -1, &rcLabel, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(hdc, hOldF);
                }

                contentY += itemH;
            }
        }

        curY += cardH + cardMarginY;
    }
}

static bool OnSettingsMouseMove(POINT pt, HWND hWnd, ModernWindowHostState* pHost)
{
    AppSettingsLocalData* pData = (AppSettingsLocalData*)pHost->config.userData;
    if (!pData) return false;

    int newGroup = -1;
    int newOption = -1;

    for (size_t gIdx = 0; gIdx < pData->groups.size(); ++gIdx)
    {
        for (size_t oIdx = 0; oIdx < pData->groups[gIdx].options.size(); ++oIdx)
        {
            if (PtInRect(&pData->groups[gIdx].options[oIdx].rcItem, pt))
            {
                newGroup = (int)gIdx;
                newOption = (int)oIdx;
                break;
            }
        }
        if (newGroup >= 0) break;
    }

    if (newGroup != pData->hoveredGroupIdx || newOption != pData->hoveredOptionIdx)
    {
        pData->hoveredGroupIdx = newGroup;
        pData->hoveredOptionIdx = newOption;
        return true;
    }

    return false;
}

static bool OnSettingsMouseDown(POINT pt, HWND hWnd, ModernWindowHostState* pHost)
{
    AppSettingsLocalData* pData = (AppSettingsLocalData*)pHost->config.userData;
    if (!pData) return false;

    for (auto& g : pData->groups)
    {
        for (auto& opt : g.options)
        {
            if (PtInRect(&opt.rcItem, pt))
            {
                if (!opt.isLocked)
                {
                    opt.isChecked = !opt.isChecked;
                    pData->isDirty = true;
                    return true;
                }
                else
                {
                    pHost->ShowToast(L"This core column is permanently locked visible.");
                    return true;
                }
            }
        }
    }

    return false;
}

static void OnSettingsButtonClicked(int buttonId, HWND hWnd, ModernWindowHostState* pHost)
{
    AppSettingsLocalData* pData = (AppSettingsLocalData*)pHost->config.userData;
    if (!pData) return;

    switch (buttonId)
    {
    case 101: // Reset to Default
    {
        ResetSettingsToDefault(pData);
        pHost->ShowToast(L"Columns reset to default configuration.");
        pHost->InvalidateContent();
        break;
    }
    case 102: // Cancel
    {
        DestroyWindow(hWnd);
        break;
    }
    case 103: // Save Changes
    {
        SaveAllSettingsToDb(pData);
        pHost->ShowToast(L"Settings saved successfully!");
        SetTimer(hWnd, 2003, 300, [](HWND hW, UINT, UINT_PTR, DWORD) {
            DestroyWindow(hW);
        });
        break;
    }
    }
}

void ShowAppSettingsDialog(HWND hWndParent)
{
    if (g_hAppSettingsDlg && IsWindow(g_hAppSettingsDlg))
    {
        ShowWindow(g_hAppSettingsDlg, SW_RESTORE);
        SetForegroundWindow(g_hAppSettingsDlg);
        return;
    }

    AppSettingsLocalData* pLocalData = new AppSettingsLocalData();
    LoadAllSettingsFromDb(pLocalData);

    ModernWindowConfig config;
    config.windowTitle = L"App Settings - TrainSim Consist Builder";
    config.className = L"TSCB_ModernAppSettingsDialogClass";
    config.defaultWidth = 880;
    config.defaultHeight = 640;
    config.isModal = true;
    config.closeOnly = true;

    // First tab: General Settings
    config.tabs = {
        { L"\xE713", L"General Settings" }
    };
    config.initialActiveTab = 0;

    // Sub-Header Ribbon - Seamlessly merges with active tab in burgundy RGB(52, 22, 27)
    config.showRibbon = true;
    config.ribbonTitle = L"Application Preferences & Table Configuration";
    config.ribbonSubtitle = L"Customize visible columns and display settings across all consist and stock library views";

    // Footer action buttons
    config.showFooter = true;
    config.footerHeightDip = 52;
    config.footerButtons = {
        { 101, L"Reset to Default", false, 150, L"\xE777" },
        { 102, L"Cancel", false, 110, nullptr },
        { 103, L"Save Changes", true, 130, nullptr }
    };

    config.userData = pLocalData;

    config.callbacks.onCalculateContentHeight = CalculateSettingsHeight;
    config.callbacks.onPaintContent = PaintSettingsContent;
    config.callbacks.onMouseMove = OnSettingsMouseMove;
    config.callbacks.onMouseDown = OnSettingsMouseDown;
    config.callbacks.onButtonClicked = OnSettingsButtonClicked;
    config.callbacks.onDestroy = [](ModernWindowHostState* pHost) {
        if (pHost && pHost->config.userData)
        {
            delete (AppSettingsLocalData*)pHost->config.userData;
            pHost->config.userData = nullptr;
        }
        g_hAppSettingsDlg = NULL;
    };

    g_hAppSettingsDlg = ShowModernWindowDialogue(hWndParent, config);
}

bool AppSettings_IsActive()
{
    return (g_hAppSettingsDlg && IsWindow(g_hAppSettingsDlg));
}
