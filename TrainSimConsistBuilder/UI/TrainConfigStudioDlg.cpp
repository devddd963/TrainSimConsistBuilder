#include "ModernEditControl.h"
#include "TrainConfigStudioDlg.h"
#include "PoolManagerDlg.h"
#include "UITheme.h"
#include "ModernMessageBox.h"
#include "CustomScrollBar.h"
#include "CustomTitleBar.h"
#include "CustomDropDownMenu.h"
#include "CustomListControl.h"
#include "FluentDragGhost.h"
#include "ModernContextMenu.h"
#include "../SRC/TrainSimConsistBuilder.h"
#include "../SRC/TrainConfig.h"
#include "../SRC/PoolManager.h"
#include "../SRC/AssetsParser.h"
#include "../SRC/ConsistWriter.h"
#include "../SRC/DatabaseManager.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#include <shellapi.h>
#include <filesystem>
#include <set>
#include <string>
#include <vector>
#include <unordered_set>
#include <algorithm>
#include <sstream>

#pragma comment(lib, "dwmapi.lib")

namespace fs = std::filesystem;

extern HFONT GetAdaptiveSystemFont();
extern HWND g_hAssetList;
extern std::vector<size_t> g_FilteredStockIndices;
extern std::vector<StockItem> g_StockCache;
extern CRITICAL_SECTION g_StockCacheCS;
extern std::wstring g_szBasePath;

static HWND g_hTrainConfigStudioDlg = NULL;

namespace StudioTheme
{
    constexpr COLORREF Background        = RGB(18, 18, 18);
    constexpr COLORREF SidebarBg         = RGB(24, 24, 24);
    constexpr COLORREF CardBg            = RGB(28, 28, 28);
    constexpr COLORREF CardHeaderBg      = RGB(34, 34, 34);
    constexpr COLORREF CardBorder        = RGB(46, 46, 46);
    constexpr COLORREF CardBorderHover   = RGB(70, 70, 70);
    constexpr COLORREF InputBg           = RGB(30, 30, 30);
    constexpr COLORREF InputBorder       = RGB(55, 55, 55);
    constexpr COLORREF InputBorderFocus  = RGB(0, 120, 215);
    constexpr COLORREF TextPrimary       = RGB(240, 240, 240);
    constexpr COLORREF TextSecondary     = RGB(160, 160, 160);
    constexpr COLORREF TextMuted         = RGB(110, 110, 110);
    constexpr COLORREF AccentBlue        = RGB(0, 120, 215);
    constexpr COLORREF AccentHover       = RGB(20, 140, 235);
    constexpr COLORREF AccentPressed     = RGB(0, 100, 185);
    constexpr COLORREF TagBg             = RGB(38, 38, 38);
    constexpr COLORREF TagBorder         = RGB(60, 60, 60);
}

// ------------------------------------------------------------------------------------------------
// Sleek Modern Input Prompt Dialog (Custom Polished Dark Modal - matching PoolManagerDlg)
// ------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
// Forward to Unified Modern Input Prompt Dialog
// ------------------------------------------------------------------------------------------------
static bool ShowStudioPrompt(HWND hParent, const std::wstring& title, const std::wstring& prompt, const std::wstring& initialVal, std::wstring& outVal, bool isNumericOnly = false, bool allowDecimal = false)
{
    return ShowModernInputPrompt(hParent, title, prompt, initialVal, outVal, isNumericOnly, allowDecimal);
}

// Studio Dialog State
// ------------------------------------------------------------------------------------------------

struct ClickControl
{
    enum Type
    {
        NONE = 0,
        TAB_0,
        TAB_1,
        BTN_NEW_BLUEPRINT,
        BTN_NEW_CATEGORY,
        BTN_DELETE_CATEGORY,
        BTN_CLONE_BLUEPRINT,
        BTN_DELETE_BLUEPRINT,
        BTN_OPEN_FOLDER,
        BTN_RESCAN,
        BTN_CAT_COLLAPSE_TOGGLE,
        BTN_CAT_HEADER,
        BTN_CAT_RENAME,
        BTN_CAT_CLONE,
        BTN_CAT_UP,
        BTN_CAT_DOWN,
        BTN_CAT_DELETE,
        BTN_CAT_ADD_SUB,
        TREE_ROW_CLICK,
        TREE_CHEVRON_CLICK,
        BTN_TREE_TOGGLE_ALL,
        CATEGORY_HEADER_CLICK,
        CONFIG_ITEM_CLICK,
        BTN_ADD_POOL_TO_RAKE,
        BTN_SAVE_BLUEPRINT,
        BTN_SWITCH_TO_BINDINGS,
        BTN_POOL_COLLAPSE_TOGGLE,
        BTN_POOL_ROLE_PICK,
        BTN_POOL_RENAME,
        BTN_POOL_CLONE,
        BTN_POOL_UP,
        BTN_POOL_DOWN,
        BTN_POOL_DELETE,
        BTN_POOL_MIN_DEC,
        BTN_POOL_MIN_INC,
        BTN_POOL_MIN_EDIT,
        BTN_POOL_MAX_DEC,
        BTN_POOL_MAX_INC,
        BTN_POOL_MAX_EDIT,
        BTN_POOL_MODE_TOGGLE,
        BTN_POOL_FLIP_TOGGLE,
        BTN_POOL_EDIT,
        BTN_TOTAL_MIN_DEC,
        BTN_TOTAL_MIN_INC,
        BTN_TOTAL_MIN_EDIT,
        BTN_TOTAL_MAX_DEC,
        BTN_TOTAL_MAX_INC,
        BTN_TOTAL_MAX_EDIT,
        BTN_TOTAL_MODE_FIXED,
        BTN_TOTAL_MODE_VARIABLE,
        BTN_TOTAL_FIXED_DEC,
        BTN_TOTAL_FIXED_INC,
        BTN_TOTAL_FIXED_EDIT,
        BTN_EDIT_NAME,
        BTN_EDIT_ID,
        BTN_EDIT_TYPE,
        BTN_EDIT_CATEGORY,
        BTN_EDIT_MAXSPEED,
        BTN_EDIT_PERFFACTOR,
        BTN_EDIT_DESC,
        BTN_BIND_SMART_MATCH,
        BTN_BIND_TOGGLE_MATCH_UNTAGGED,
        BTN_POOL_CLEAR_TAGS,
        BTN_BIND_SAVE,
        BTN_BIND_OPEN_FOLDER,
        BTN_BIND_POOL_COLLAPSE_TOGGLE,
        BTN_BIND_POOL_MODE_TOGGLE,
        BTN_BIND_POOL_FLIP_TOGGLE,
        BTN_BIND_POOL_COPY_UNITS,
        BTN_BIND_POOL_PASTE_UNITS,
        BTN_BIND_POOL_CLEAR_UNITS,
        BTN_BIND_TEST_GENERATE,
        BTN_UNIT_REMOVE,
        BTN_UNIT_FLIP_TOGGLE
    } type = NONE;

    RECT rc = { 0 };
    int index = -1;
    int subIndex = -1;
    std::wstring tag;
};

struct StudioDlgState
{
    HWND hWnd = NULL;
    HWND hParent = NULL;
    HWND hTitleBar = NULL;
    int activeTab = 0; // 0 = Train Blueprints, 1 = Rolling Stock Bindings

    // Selected Blueprint & Categories
    int selectedConfigIdx = -1;
    std::wstring selectedCategory = L"";
    std::vector<std::wstring> categoryOrder;
    std::unordered_set<std::wstring> collapsedCategories;
    bool isFixedUnits = true;

    // Category Card Drag & Hits
    struct CategoryCardHit {
        int catIdx = -1;
        std::wstring category;
        RECT rcCard = { 0 };
        RECT rcHeader = { 0 };
    };
    std::vector<CategoryCardHit> categoryCardHits;

    bool isPotentialCatDrag = false;
    bool isCatDragging = false;
    int potentialCatDragIdx = -1;
    int draggingCatIdx = -1;
    int catDropTargetIdx = -1;
    RECT rcCatDropIndicator = { 0 };
    POINT ptCatDragStart = { 0, 0 };

    // Blueprint Pool Cards Drag & Collapse
    struct BlueprintPoolCardHit {
        int poolIdx = -1;
        RECT rcCard = { 0 };
        RECT rcHeader = { 0 };
    };
    std::vector<BlueprintPoolCardHit> bpPoolCardHits;
    std::unordered_set<int> collapsedBlueprintPools;
    std::unordered_set<int> collapsedBindingPools;

    bool isPotentialBpPoolDrag = false;
    bool isBpPoolDragging = false;
    int potentialBpPoolDragIdx = -1;
    int draggingBpPoolIdx = -1;
    int bpPoolDropTargetIdx = -1;
    RECT rcBpPoolDropIndicator = { 0 };
    POINT ptBpPoolDragStart = { 0, 0 };

    // Rolling Stock Bindings (Tab 1) Hits & Unit Drag State
    struct BindingPoolCardHit {
        int poolIdx = -1;
        RECT rcCard = { 0 };
        RECT rcHeader = { 0 };
    };
    std::vector<BindingPoolCardHit> bindingPoolCardHits;

    struct BindingUnitChipHit {
        int poolIdx = -1;
        int unitIdx = -1;
        RECT rcChip = { 0 };
    };
    std::vector<BindingUnitChipHit> bindingUnitChipHits;

    struct BindingUnitsBoxHit {
        int poolIdx = -1;
        RECT rcUnitsBox = { 0 };
    };
    std::vector<BindingUnitsBoxHit> bindingUnitsBoxHits;

    bool isPotentialUnitDrag = false;
    bool isUnitDragging = false;
    POINT ptUnitDragStart = { 0, 0 };
    int unitDragSourcePool = -1;
    int unitDragSourceUnitIdx = -1;
    int unitDropTargetPool = -1;
    int unitDropTargetUnitIdx = -1;
    RECT rcUnitDropIndicator = { 0 };

        // Blueprint In-Place Edit Controls
    HWND hEditBpName = NULL;
    HWND hEditBpId = NULL;
    HWND hEditBpType = NULL;
    HWND hEditBpCategory = NULL;
    HWND hEditBpSpeed = NULL;
    HWND hEditBpPerf = NULL;
    HWND hEditBpDesc = NULL;
    bool isSyncingBpEdits = false;

    TrainConfigManager::TrainConfig activeConfig;
    TrainConfigManager::TrainBinding activeBinding;
    bool isDirtyBlueprint = false;
    bool isDirtyBindings = false;
    bool matchUntaggedByName = false;
    float matchUntaggedAnim = 0.0f;

    // Scroll States
    int sidebarScrollY = 0;
    int editorScrollY = 0;
    int pageScrollY = 0;
    int bindingsScrollY = 0;
    int totalSidebarH = 0;
    int totalEditorH = 0;
    int totalPageH = 0;
    int totalBindingsH = 0;
    RECT rcPoolsBoxLast = { 0, 0, 0, 0 };

    CustomScrollBar m_sidebarScroll;
    CustomScrollBar m_editorScroll;
    CustomScrollBar m_pageScroll;
    CustomScrollBar m_bindingsScroll;

    // Fonts
    HFONT hFontTitle = NULL;
    HFONT hFontMain = NULL;
    HFONT hFontBold = NULL;
    HFONT hFontSmall = NULL;
    HFONT hFontBadge = NULL;
    HFONT hFontIcon = NULL;
    HFONT hFontIconSmall = NULL;

    // Interactive Controls
    std::vector<ClickControl> clickControls;
    int hoveredControlIdx = -1;
    int pressedControlIdx = -1;

    // Auto-repeat on button hold (parity with PoolManagerDlg)
    ClickControl::Type repeatAction = ClickControl::NONE;
    int repeatPoolIdx = -1;
    int repeatHoldCount = 0;

    // Splitter state for resizable left sidebar (compact default 280px)
    int sidebarWidth = 280;
    bool isDraggingSplitter = false;
    int dragSplitterStartX = 0;
    int dragSidebarStartW = 280;
    RECT rcSplitter = { 0 };

    // Sandboxed File/Consist Tree Explorer State
    struct TreeExplorerItem
    {
        enum ItemType { ITEM_FOLDER, ITEM_TRAIN };
        ItemType type = ITEM_FOLDER;

        std::wstring name;
        std::wstring category;
        std::wstring relPath;
        std::wstring fullPath;
        int depth = 0;
        int configIndex = -1;
        int trainCount = 0;

        bool isExpanded = true;
        bool isSelected = false;
        bool isCut = false;

        RECT rcRow = { 0 };
        RECT rcChevron = { 0 };
    };
    std::vector<TreeExplorerItem> treeItems;
    int hoveredTreeItemIdx = -1;

    // Clipboard State
    enum ClipboardOp { CLIP_NONE = 0, CLIP_CUT, CLIP_COPY };
    ClipboardOp clipboardOp = CLIP_NONE;
    bool clipIsTrain = false;
    std::wstring clipSourcePath;
    std::wstring clipName;

    // Tree Item Drag & Drop State
    bool isPotentialTreeDrag = false;
    bool isTreeDragging = false;
    POINT ptTreeDragStart = { 0, 0 };
    int draggedTreeItemIdx = -1;
    int dropTargetTreeFolderIdx = -1;
    RECT rcTreeDropIndicator = { 0 };

    // Drag-Drop state into Tab 1
    int dragHoverPoolIdx = -1;

    void RefreshCategoryOrder()
    {
        auto discovered = TrainConfigManager::GetCategories();
        std::vector<std::wstring> newOrder;
        for (const auto& c : categoryOrder)
        {
            if (std::find(discovered.begin(), discovered.end(), c) != discovered.end())
            {
                newOrder.push_back(c);
            }
        }
        for (const auto& c : discovered)
        {
            if (std::find(newOrder.begin(), newOrder.end(), c) == newOrder.end())
            {
                newOrder.push_back(c);
            }
        }
        categoryOrder = newOrder;
        if (categoryOrder.empty() && !discovered.empty())
        {
            categoryOrder = discovered;
        }
        if (!categoryOrder.empty())
        {
            if (selectedCategory.empty() || std::find(categoryOrder.begin(), categoryOrder.end(), selectedCategory) == categoryOrder.end())
            {
                selectedCategory = categoryOrder[0];
            }
        }
        else
        {
            selectedCategory = L"";
        }
    }

    void SwitchToTab(int tabIndex)
    {
        if (!activeConfig.filePath.empty())
        {
            TrainConfigManager::SaveTrainConfig(activeConfig.filePath, activeConfig);
        }
        if (isDirtyBindings && !activeConfig.id.empty())
        {
            activeBinding.trainID = activeConfig.id;
            activeBinding.configName = activeConfig.name;
            TrainConfigManager::SaveTrainBinding(activeConfig, activeBinding);
            isDirtyBindings = false;
        }
        activeTab = tabIndex;
        if (hTitleBar && IsWindow(hTitleBar))
        {
            CustomTitleBar_SetActiveTab(hTitleBar, tabIndex);
            InvalidateRect(hTitleBar, NULL, TRUE);
            UpdateWindow(hTitleBar);
        }

        // Reset editor scroll positions on tab change (preserve sidebar scroll)
        m_editorScroll.SetPos(0);
        m_pageScroll.SetPos(0);
        m_bindingsScroll.SetPos(0);
        editorScrollY = 0;
        pageScrollY = 0;
        bindingsScrollY = 0;

        ShowEditorFields(activeTab == 0 && !selectedCategory.empty() && selectedConfigIdx >= 0);

        if (activeTab == 1)
        {
            TrainConfigManager::LoadTrainBinding(activeConfig, activeBinding);
            if (activeBinding.pools.size() < activeConfig.pools.size())
            {
                activeBinding.pools.resize(activeConfig.pools.size());
            }
            for (size_t p = 0; p < activeConfig.pools.size(); ++p)
            {
                activeBinding.pools[p].poolName = activeConfig.pools[p].poolName;
            }
        }

        InvalidateRect(hWnd, NULL, TRUE);
        UpdateWindow(hWnd);
    }

    void PopulateFieldsFromActiveConfig()
    {
        if (activeConfig.minLength == activeConfig.maxLength && activeConfig.minLength > 0)
        {
            isFixedUnits = true;
        }
        else if (activeConfig.minLength > 0 || activeConfig.maxLength > 0)
        {
            isFixedUnits = false;
        }
        else
        {
            isFixedUnits = true;
            activeConfig.minLength = 12;
            activeConfig.maxLength = 12;
        }
        TrainConfigManager::LoadTrainBinding(activeConfig, activeBinding);
        if (activeBinding.pools.size() < activeConfig.pools.size())
        {
            activeBinding.pools.resize(activeConfig.pools.size());
        }
        for (size_t p = 0; p < activeConfig.pools.size(); ++p)
        {
            activeBinding.pools[p].poolName = activeConfig.pools[p].poolName;
        }
    }
    void SyncActiveConfigFromFields() {}
    void ShowEditorFields(bool bShow)
    {
        int cmd = bShow ? SW_SHOW : SW_HIDE;
        HWND fields[] = { hEditBpName, hEditBpId, hEditBpType, hEditBpCategory, hEditBpSpeed, hEditBpPerf, hEditBpDesc };
        for (HWND hEd : fields)
        {
            if (hEd && IsWindow(hEd)) ShowWindow(hEd, cmd);
        }
    }
};

static void SyncBlueprintEditsFromConfig(StudioDlgState* pState)
{
    if (!pState) return;
    pState->isSyncingBpEdits = true;
    if (pState->hEditBpName && IsWindow(pState->hEditBpName))
        SetWindowTextW(pState->hEditBpName, pState->activeConfig.name.c_str());
    if (pState->hEditBpId && IsWindow(pState->hEditBpId))
        SetWindowTextW(pState->hEditBpId, pState->activeConfig.id.c_str());
    if (pState->hEditBpType && IsWindow(pState->hEditBpType))
        SetWindowTextW(pState->hEditBpType, pState->activeConfig.trainType.c_str());
    if (pState->hEditBpCategory && IsWindow(pState->hEditBpCategory))
        SetWindowTextW(pState->hEditBpCategory, pState->activeConfig.category.c_str());

    std::wstring speedStr = (pState->activeConfig.maxSpeedKmph > 0.0) ? std::to_wstring((int)pState->activeConfig.maxSpeedKmph) : L"";
    if (pState->hEditBpSpeed && IsWindow(pState->hEditBpSpeed))
        SetWindowTextW(pState->hEditBpSpeed, speedStr.c_str());

    wchar_t szPerf[64] = { 0 };
    swprintf_s(szPerf, 64, (pState->activeConfig.perfFactor == (int)pState->activeConfig.perfFactor) ? L"%.1f" : L"%.3f", pState->activeConfig.perfFactor);
    std::wstring perfStr = (pState->activeConfig.perfFactor > 0.0) ? szPerf : L"1.0";
    if (pState->hEditBpPerf && IsWindow(pState->hEditBpPerf))
        SetWindowTextW(pState->hEditBpPerf, perfStr.c_str());

    if (pState->hEditBpDesc && IsWindow(pState->hEditBpDesc))
        SetWindowTextW(pState->hEditBpDesc, pState->activeConfig.description.c_str());
    pState->isSyncingBpEdits = false;
}


#define TIMER_STUDIO_REPEAT_ID 8899

static void ExecuteStudioStepAction(StudioDlgState* pState, ClickControl::Type type, int poolIdx, int step)
{
    if (!pState) return;

    if (type == ClickControl::BTN_TOTAL_MIN_DEC)
    {
        pState->activeConfig.minLength = (std::max)(0, pState->activeConfig.minLength - step);
        pState->isDirtyBlueprint = true;
    }
    else if (type == ClickControl::BTN_TOTAL_MIN_INC)
    {
        pState->activeConfig.minLength += step;
        if (pState->activeConfig.minLength > pState->activeConfig.maxLength)
            pState->activeConfig.maxLength = pState->activeConfig.minLength;
        pState->isDirtyBlueprint = true;
    }
    else if (type == ClickControl::BTN_TOTAL_MAX_DEC)
    {
        pState->activeConfig.maxLength = (std::max)(1, pState->activeConfig.maxLength - step);
        if (pState->activeConfig.minLength > pState->activeConfig.maxLength)
            pState->activeConfig.minLength = pState->activeConfig.maxLength;
        pState->isDirtyBlueprint = true;
    }
    else if (type == ClickControl::BTN_TOTAL_MAX_INC)
    {
        pState->activeConfig.maxLength += step;
        pState->isDirtyBlueprint = true;
    }
    else if (type == ClickControl::BTN_TOTAL_FIXED_DEC)
    {
        pState->activeConfig.minLength = (std::max)(1, pState->activeConfig.minLength - step);
        pState->activeConfig.maxLength = pState->activeConfig.minLength;
        pState->isDirtyBlueprint = true;
    }
    else if (type == ClickControl::BTN_TOTAL_FIXED_INC || type == ClickControl::BTN_TOTAL_FIXED_EDIT)
    {
        pState->activeConfig.minLength += step;
        pState->activeConfig.maxLength = pState->activeConfig.minLength;
        pState->isDirtyBlueprint = true;
    }
    else if (poolIdx >= 0 && poolIdx < (int)pState->activeConfig.pools.size())
    {
        auto& pool = pState->activeConfig.pools[poolIdx];
        if (type == ClickControl::BTN_POOL_MIN_DEC)
        {
            pool.minCount = (std::max)(0, pool.minCount - step);
            pState->isDirtyBlueprint = true;
        }
        else if (type == ClickControl::BTN_POOL_MIN_INC)
        {
            pool.minCount += step;
            if (pool.minCount > pool.maxCount)
                pool.maxCount = pool.minCount;
            pState->isDirtyBlueprint = true;
        }
        else if (type == ClickControl::BTN_POOL_MAX_DEC)
        {
            pool.maxCount = (std::max)(1, pool.maxCount - step);
            if (pool.minCount > pool.maxCount)
                pool.minCount = pool.maxCount;
            pState->isDirtyBlueprint = true;
        }
        else if (type == ClickControl::BTN_POOL_MAX_INC)
        {
            pool.maxCount += step;
            pState->isDirtyBlueprint = true;
        }
    }
}

static void DrawSolidYellowDropIndicator(HDC hdc, const RECT& rc)
{
    if (rc.right <= rc.left && rc.bottom <= rc.top) return;

    COLORREF yellowCol = RGB(255, 215, 0);
    HBRUSH hbrYellow = CreateSolidBrush(yellowCol);
    HPEN hpenYellow = CreatePen(PS_SOLID, 1, yellowCol);
    HGDIOBJ holdBr = SelectObject(hdc, hbrYellow);
    HGDIOBJ holdPen = SelectObject(hdc, hpenYellow);

    int midY = (rc.top + rc.bottom) / 2;
    int barH = 3;
    RECT rcBar = { rc.left, midY - barH / 2, rc.right, midY + barH / 2 + 1 };
    FillRect(hdc, &rcBar, hbrYellow);

    // Left triangle
    POINT ptLeft[3] = { { rc.left, midY - 5 }, { rc.left, midY + 5 }, { rc.left + 7, midY } };
    Polygon(hdc, ptLeft, 3);

    // Right triangle
    POINT ptRight[3] = { { rc.right, midY - 5 }, { rc.right, midY + 5 }, { rc.right - 7, midY } };
    Polygon(hdc, ptRight, 3);

    SelectObject(hdc, holdBr);
    SelectObject(hdc, holdPen);
    DeleteObject(hbrYellow);
    DeleteObject(hpenYellow);
}

static void DrawCustomRadioButton(HDC hdc, const RECT& rcCircle, bool isSelected, bool isHovered)
{
    int cx = rcCircle.left + (rcCircle.right - rcCircle.left) / 2;
    int cy = rcCircle.top + (rcCircle.bottom - rcCircle.top) / 2;
    int R = 6; // Outer ring radius

    COLORREF bg = isHovered ? RGB(45, 45, 50) : RGB(28, 28, 32);
    COLORREF border = isSelected ? StudioTheme::AccentBlue : (isHovered ? RGB(110, 110, 115) : RGB(75, 75, 80));

    HBRUSH hbr = CreateSolidBrush(bg);
    HPEN hpen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ holdBr = SelectObject(hdc, hbr);
    HGDIOBJ holdPen = SelectObject(hdc, hpen);

    Ellipse(hdc, cx - R, cy - R, cx + R + 1, cy + R + 1);

    if (isSelected)
    {
        int r = 3; // Inner dot radius
        COLORREF dotCol = StudioTheme::AccentBlue;
        HBRUSH hbrDot = CreateSolidBrush(dotCol);
        HPEN hpenDot = CreatePen(PS_SOLID, 1, dotCol);
        SelectObject(hdc, hbrDot);
        SelectObject(hdc, hpenDot);
        Ellipse(hdc, cx - r, cy - r, cx + r + 1, cy + r + 1);
        SelectObject(hdc, holdBr);
        SelectObject(hdc, holdPen);
        DeleteObject(hbrDot);
        DeleteObject(hpenDot);
    }

    SelectObject(hdc, holdBr);
    SelectObject(hdc, holdPen);
    DeleteObject(hbr);
    DeleteObject(hpen);
}

static void DrawModernBtn(HDC hdc, const RECT& rc, const wchar_t* text, bool isHover, bool isPressed, bool isAccent, HFONT hFont, HFONT hIconFont = NULL, const wchar_t* iconGlyph = NULL)
{
    COLORREF bgCol;
    COLORREF borderCol;
    COLORREF textCol;

    if (isAccent)
    {
        bgCol = isPressed ? StudioTheme::AccentPressed : (isHover ? StudioTheme::AccentHover : StudioTheme::AccentBlue);
        borderCol = bgCol;
        textCol = RGB(255, 255, 255);
    }
    else
    {
        bgCol = isPressed ? RGB(32, 32, 32) : (isHover ? RGB(46, 46, 46) : RGB(36, 36, 36));
        borderCol = isHover ? RGB(75, 75, 75) : StudioTheme::CardBorder;
        textCol = isHover ? RGB(255, 255, 255) : StudioTheme::TextPrimary;
    }

    HBRUSH hbr = CreateSolidBrush(bgCol);
    HPEN hPen = CreatePen(PS_SOLID, 1, borderCol);
    HBRUSH holdBr = (HBRUSH)SelectObject(hdc, hbr);
    HPEN holdPen = (HPEN)SelectObject(hdc, hPen);

    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);

    SelectObject(hdc, holdBr);
    SelectObject(hdc, holdPen);
    DeleteObject(hbr);
    DeleteObject(hPen);

    SetBkMode(hdc, TRANSPARENT);

    if (iconGlyph && wcscmp(iconGlyph, L"__TRI_DOWN__") == 0)
    {
        int midX = (rc.left + rc.right) / 2;
        int midY = (rc.top + rc.bottom) / 2;
        POINT pts[3] = { { midX - 4, midY - 2 }, { midX + 4, midY - 2 }, { midX, midY + 3 } };
        HBRUSH hbrTri = CreateSolidBrush(textCol);
        HPEN hpenTri = CreatePen(PS_SOLID, 1, textCol);
        SelectObject(hdc, hbrTri);
        SelectObject(hdc, hpenTri);
        Polygon(hdc, pts, 3);
        DeleteObject(hbrTri);
        DeleteObject(hpenTri);
        return;
    }
    if (iconGlyph && wcscmp(iconGlyph, L"__TRI_UP__") == 0)
    {
        int midX = (rc.left + rc.right) / 2;
        int midY = (rc.top + rc.bottom) / 2;
        POINT pts[3] = { { midX - 4, midY + 2 }, { midX + 4, midY + 2 }, { midX, midY - 3 } };
        HBRUSH hbrTri = CreateSolidBrush(textCol);
        HPEN hpenTri = CreatePen(PS_SOLID, 1, textCol);
        SelectObject(hdc, hbrTri);
        SelectObject(hdc, hpenTri);
        Polygon(hdc, pts, 3);
        DeleteObject(hbrTri);
        DeleteObject(hpenTri);
        return;
    }

    if (iconGlyph && iconGlyph[0] != L'\0' && text && text[0] != L'\0')
    {
        SIZE szText = { 0 };
        SelectObject(hdc, hFont);
        GetTextExtentPoint32W(hdc, text, (int)wcslen(text), &szText);

        SIZE szIcon = { 0 };
        SelectObject(hdc, hIconFont ? hIconFont : hFont);
        GetTextExtentPoint32W(hdc, iconGlyph, (int)wcslen(iconGlyph), &szIcon);

        int iconW = (szIcon.cx > 12) ? szIcon.cx : 14;
        int spacing = 4;
        int totalW = iconW + spacing + szText.cx;
        int btnW = rc.right - rc.left;
        int startX = rc.left + (btnW - totalW) / 2;
        if (startX < rc.left + 4) startX = rc.left + 4;

        RECT rcIcon = { startX, rc.top, startX + iconW, rc.bottom };
        SelectObject(hdc, hIconFont ? hIconFont : hFont);
        SetTextColor(hdc, textCol);
        DrawTextW(hdc, iconGlyph, -1, &rcIcon, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        RECT rcText = { startX + iconW + spacing, rc.top, rc.right - 2, rc.bottom };
        SelectObject(hdc, hFont);
        DrawTextW(hdc, text, -1, &rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    else if (iconGlyph && iconGlyph[0] != L'\0')
    {
        RECT rcIcon = rc;
        SelectObject(hdc, hIconFont ? hIconFont : hFont);
        SetTextColor(hdc, textCol);
        DrawTextW(hdc, iconGlyph, -1, &rcIcon, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    else
    {
        RECT rcText = rc;
        SelectObject(hdc, hFont);
        SetTextColor(hdc, textCol);
        DrawTextW(hdc, text, -1, &rcText, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
}

static TrainConfigManager::TrainBindingPool* GetBindingPoolByIndex(TrainConfigManager::TrainBinding& binding, size_t poolIdx, const std::wstring& poolName = L"")
{
    if (poolIdx >= binding.pools.size())
    {
        binding.pools.resize(poolIdx + 1);
    }
    if (!poolName.empty())
    {
        binding.pools[poolIdx].poolName = poolName;
    }
    return &binding.pools[poolIdx];
}

static int AutoPopulateBlueprintBindings(const TrainConfigManager::TrainConfig& cfg, TrainConfigManager::TrainBinding& outBinding, bool matchUntaggedByName = false)
{
    EnterCriticalSection(&g_StockCacheCS);
    if (g_StockCache.empty())
    {
        LeaveCriticalSection(&g_StockCacheCS);
        return 0;
    }

    int totalAdded = 0;
    for (size_t p = 0; p < cfg.pools.size(); ++p)
    {
        const auto& pool = cfg.pools[p];
        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(outBinding, p, pool.poolName);
        if (!pBP) continue;

        std::vector<std::wstring> tags;
        std::wstringstream ss(pool.filterTag);
        std::wstring item;
        while (std::getline(ss, item, L','))
        {
            size_t first = item.find_first_not_of(L" \t\r\n");
            size_t last = item.find_last_not_of(L" \t\r\n");
            if (first != std::wstring::npos && last != std::wstring::npos)
            {
                tags.push_back(item.substr(first, (last - first + 1)));
            }
        }

        if (tags.empty() && !matchUntaggedByName)
        {
            continue; // Leave untagged pools unassigned when toggle is OFF
        }

        auto containsCI = [](const std::wstring& hay, const std::wstring& needle) -> bool {
            if (needle.empty()) return false;
            auto it = std::search(hay.begin(), hay.end(), needle.begin(), needle.end(),
                [](wchar_t a, wchar_t b) { return towlower(a) == towlower(b); });
            return it != hay.end();
        };

        for (const auto& stock : g_StockCache)
        {
            if (pBP->units.size() >= 24) break;

            bool tagMatch = false;
            if (tags.empty())
            {
                // Match untagged pool by poolName against filename, folder, category, and details
                if (!pool.poolName.empty() &&
                    (containsCI(stock.szFileName, pool.poolName) ||
                     containsCI(stock.szFolder, pool.poolName) ||
                     containsCI(stock.szCategory, pool.poolName) ||
                     containsCI(stock.szDetails, pool.poolName)))
                {
                    tagMatch = true;
                }
            }
            else
            {
                for (const auto& t : tags)
                {
                    if (containsCI(stock.szFileName, t) ||
                        containsCI(stock.szFolder, t) ||
                        containsCI(stock.szCategory, t) ||
                        containsCI(stock.szDetails, t))
                    {
                        tagMatch = true;
                        break;
                    }
                }
            }

            if (tagMatch)
            {
                bool exists = false;
                for (const auto& u : pBP->units)
                {
                    if (_wcsicmp(u.szFileName.c_str(), stock.szFileName.c_str()) == 0 &&
                        _wcsicmp(u.szFolder.c_str(), stock.szFolder.c_str()) == 0)
                    {
                        exists = true;
                        break;
                    }
                }

                if (!exists)
                {
                    PoolManager::PoolUnit pu;
                    pu.szFileName = stock.szFileName;
                    pu.szFolder = stock.szFolder;
                    pu.isEngine = (_wcsicmp(stock.szExtension.c_str(), L".eng") == 0);
                    pu.flipMode = PoolManager::UnitFlipMode::Auto;
                    pBP->units.push_back(pu);
                    totalAdded++;
                }
            }
        }
    }

    LeaveCriticalSection(&g_StockCacheCS);
    return totalAdded;
}



// ------------------------------------------------------------------------------------------------
// Helper: Calculate Target Slot & Drop Indicator for Binding Unit Dragging (Tab 1)
// ------------------------------------------------------------------------------------------------

static int GetBindingUnitDropTarget(const StudioDlgState* pState, int hitPool, POINT ptClient, RECT& outDropIndicator)
{
    outDropIndicator = { 0, 0, 0, 0 };
    if (!pState || hitPool < 0 || hitPool >= (int)pState->activeConfig.pools.size())
        return 0;

    const auto& bp = pState->activeConfig.pools[hitPool];
    int unitCount = 0;
    for (const auto& bpool : pState->activeBinding.pools)
    {
        if (bpool.poolName == bp.poolName)
        {
            unitCount = (int)bpool.units.size();
            break;
        }
    }

    if (unitCount == 0)
    {
        for (const auto& ubh : pState->bindingUnitsBoxHits)
        {
            if (ubh.poolIdx == hitPool)
            {
                outDropIndicator = { ubh.rcUnitsBox.left + 10, ubh.rcUnitsBox.top + 10, ubh.rcUnitsBox.right - 10, ubh.rcUnitsBox.top + 14 };
                break;
            }
        }
        return 0;
    }

    // 1. Direct hit on an existing chip
    for (const auto& uch : pState->bindingUnitChipHits)
    {
        if (uch.poolIdx == hitPool)
        {
            if (PtInRect(&uch.rcChip, ptClient))
            {
                int midY = (uch.rcChip.top + uch.rcChip.bottom) / 2;
                if (ptClient.y < midY)
                {
                    outDropIndicator = { uch.rcChip.left - 2, uch.rcChip.top - 2, uch.rcChip.right + 2, uch.rcChip.top + 2 };
                    return uch.unitIdx;
                }
                else
                {
                    outDropIndicator = { uch.rcChip.left - 2, uch.rcChip.bottom - 2, uch.rcChip.right + 2, uch.rcChip.bottom + 2 };
                    return uch.unitIdx + 1;
                }
            }
        }
    }

    // 2. Cursor in units box or between chips: find closest chip
    for (const auto& ubh : pState->bindingUnitsBoxHits)
    {
        if (ubh.poolIdx == hitPool)
        {
            if (PtInRect(&ubh.rcUnitsBox, ptClient))
            {
                int minDistance = 999999;
                const StudioDlgState::BindingUnitChipHit* pClosest = nullptr;

                for (const auto& uch : pState->bindingUnitChipHits)
                {
                    if (uch.poolIdx == hitPool)
                    {
                        int cx = (uch.rcChip.left + uch.rcChip.right) / 2;
                        int cy = (uch.rcChip.top + uch.rcChip.bottom) / 2;
                        int dist = (ptClient.x - cx) * (ptClient.x - cx) + (ptClient.y - cy) * (ptClient.y - cy);
                        if (dist < minDistance)
                        {
                            minDistance = dist;
                            pClosest = &uch;
                        }
                    }
                }

                if (pClosest)
                {
                    int cy = (pClosest->rcChip.top + pClosest->rcChip.bottom) / 2;
                    if (ptClient.y < cy)
                    {
                        outDropIndicator = { pClosest->rcChip.left - 2, pClosest->rcChip.top - 2, pClosest->rcChip.right + 2, pClosest->rcChip.top + 2 };
                        return pClosest->unitIdx;
                    }
                    else
                    {
                        outDropIndicator = { pClosest->rcChip.left - 2, pClosest->rcChip.bottom - 2, pClosest->rcChip.right + 2, pClosest->rcChip.bottom + 2 };
                        return pClosest->unitIdx + 1;
                    }
                }
                return unitCount;
            }
        }
    }

    return unitCount;
}

// ------------------------------------------------------------------------------------------------
// Sandboxed Tree Explorer Helpers
// ------------------------------------------------------------------------------------------------

static void BuildTreeExplorer(StudioDlgState* pState)
{
    pState->treeItems.clear();
    std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
    pState->categoryOrder = TrainConfigManager::GetCategories();

    std::set<std::wstring> allCategories(pState->categoryOrder.begin(), pState->categoryOrder.end());
    for (const auto& cfg : TrainConfigManager::g_LoadedConfigsCache)
    {
        if (!cfg.category.empty())
        {
            allCategories.insert(cfg.category);
            size_t slashPos = 0;
            while ((slashPos = cfg.category.find(L'\\', slashPos)) != std::wstring::npos)
            {
                allCategories.insert(cfg.category.substr(0, slashPos));
                slashPos++;
            }
        }
    }
    std::vector<std::wstring> sortedCats(allCategories.begin(), allCategories.end());

    // Root-level trains (empty category)
    for (size_t c = 0; c < TrainConfigManager::g_LoadedConfigsCache.size(); ++c)
    {
        const auto& cfg = TrainConfigManager::g_LoadedConfigsCache[c];
        if (cfg.category.empty())
        {
            StudioDlgState::TreeExplorerItem it;
            it.type = StudioDlgState::TreeExplorerItem::ITEM_TRAIN;
            it.name = cfg.name;
            it.category = L"";
            it.relPath = cfg.relativePath;
            try { it.fullPath = fs::path(cfg.filePath).parent_path().wstring(); } catch (...) { it.fullPath = cfg.filePath; }
            it.depth = 0;
            it.configIndex = (int)c;
            it.isSelected = ((int)c == pState->selectedConfigIdx);
            it.isCut = (pState->clipboardOp == StudioDlgState::CLIP_CUT && pState->clipSourcePath == it.fullPath);
            pState->treeItems.push_back(it);
        }
    }

    // Folders and direct trains
    for (const auto& cat : sortedCats)
    {
        bool isAncestorCollapsed = false;
        size_t slashPos = 0;
        while ((slashPos = cat.find(L'\\', slashPos)) != std::wstring::npos)
        {
            std::wstring parentPrefix = cat.substr(0, slashPos);
            if (pState->collapsedCategories.count(parentPrefix) > 0)
            {
                isAncestorCollapsed = true;
                break;
            }
            slashPos++;
        }
        if (isAncestorCollapsed) continue;

        int depth = 0;
        for (wchar_t ch : cat) { if (ch == L'\\') depth++; }

        bool isExpanded = (pState->collapsedCategories.count(cat) == 0);
        bool isFolderSelected = (pState->selectedCategory == cat && pState->selectedConfigIdx < 0);

        std::wstring leafName = cat;
        size_t lastSlash = cat.rfind(L'\\');
        if (lastSlash != std::wstring::npos) leafName = cat.substr(lastSlash + 1);

        int catCount = 0;
        std::vector<size_t> directTrains;
        for (size_t c = 0; c < TrainConfigManager::g_LoadedConfigsCache.size(); ++c)
        {
            if (TrainConfigManager::g_LoadedConfigsCache[c].category == cat)
            {
                catCount++;
                directTrains.push_back(c);
            }
        }

        StudioDlgState::TreeExplorerItem fItem;
        fItem.type = StudioDlgState::TreeExplorerItem::ITEM_FOLDER;
        fItem.name = leafName;
        fItem.category = cat;
        fItem.relPath = cat;
        fItem.fullPath = root + L"\\" + cat;
        fItem.depth = depth;
        fItem.trainCount = catCount;
        fItem.isExpanded = isExpanded;
        fItem.isSelected = isFolderSelected;
        fItem.isCut = (pState->clipboardOp == StudioDlgState::CLIP_CUT && pState->clipSourcePath == fItem.fullPath);
        pState->treeItems.push_back(fItem);

        if (isExpanded)
        {
            for (size_t cIdx : directTrains)
            {
                const auto& cfg = TrainConfigManager::g_LoadedConfigsCache[cIdx];
                StudioDlgState::TreeExplorerItem tItem;
                tItem.type = StudioDlgState::TreeExplorerItem::ITEM_TRAIN;
                tItem.name = cfg.name;
                tItem.category = cat;
                tItem.relPath = cfg.relativePath;
                try { tItem.fullPath = fs::path(cfg.filePath).parent_path().wstring(); } catch (...) { tItem.fullPath = cfg.filePath; }
                tItem.depth = depth + 1;
                tItem.configIndex = (int)cIdx;
                tItem.isSelected = ((int)cIdx == pState->selectedConfigIdx);
                tItem.isCut = (pState->clipboardOp == StudioDlgState::CLIP_CUT && pState->clipSourcePath == tItem.fullPath);
                pState->treeItems.push_back(tItem);
            }
        }
    }
}

static void ExecuteTreePaste(HWND hWnd, StudioDlgState* pState, const std::wstring& targetCategory)
{
    if (pState->clipboardOp == StudioDlgState::CLIP_NONE || pState->clipSourcePath.empty())
        return;

    std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
    std::wstring targetDir = targetCategory.empty() ? root : (root + L"\\" + targetCategory);
    try
    {
        fs::create_directories(targetDir);
        fs::path srcP(pState->clipSourcePath);
        if (!fs::exists(srcP)) return;

        std::wstring leaf = srcP.filename().wstring();
        fs::path destP = fs::path(targetDir) / leaf;

        if (pState->clipboardOp == StudioDlgState::CLIP_COPY)
        {
            if (fs::exists(destP))
            {
                int copyIdx = 1;
                while (fs::exists(destP))
                {
                    std::wstring newLeaf = leaf + (copyIdx == 1 ? L" - Copy" : (L" - Copy (" + std::to_wstring(copyIdx) + L")"));
                    destP = fs::path(targetDir) / newLeaf;
                    copyIdx++;
                }
            }
            fs::copy(srcP, destP, fs::copy_options::recursive);
        }
        else if (pState->clipboardOp == StudioDlgState::CLIP_CUT)
        {
            if (fs::exists(destP) && fs::canonical(srcP) != fs::canonical(destP))
            {
                int copyIdx = 1;
                while (fs::exists(destP))
                {
                    std::wstring newLeaf = leaf + (copyIdx == 1 ? L" - Moved" : (L" - Moved (" + std::to_wstring(copyIdx) + L")"));
                    destP = fs::path(targetDir) / newLeaf;
                    copyIdx++;
                }
            }
            if (fs::canonical(srcP) != fs::canonical(destP))
            {
                fs::rename(srcP, destP);
            }
            pState->clipboardOp = StudioDlgState::CLIP_NONE;
            pState->clipSourcePath.clear();
        }

        TrainConfigManager::ScanTrainConfigs();
        pState->RefreshCategoryOrder();
        pState->selectedCategory = targetCategory;
        InvalidateRect(hWnd, NULL, FALSE);
    }
    catch (...) {}
}

static void HandleTreeContextMenuCmd(HWND hWnd, StudioDlgState* pState, int cmd, int itemIdx)
{
    std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
    if (cmd == 101) // Duplicate / Clone Train
    {
        if (pState->selectedConfigIdx >= 0 && pState->selectedConfigIdx < (int)TrainConfigManager::g_LoadedConfigsCache.size())
        {
            const auto& cur = TrainConfigManager::g_LoadedConfigsCache[pState->selectedConfigIdx];
            std::wstring newID;
            if (ShowStudioPrompt(hWnd, L"Clone Train Blueprint", L"Enter new unique Train ID for cloned blueprint (no spaces):", cur.id + L"_COPY", newID))
            {
                if (!newID.empty())
                {
                    TrainConfigManager::TrainConfig cfg = cur;
                    cfg.id = newID;
                    cfg.name = cur.name + L" (Copy)";
                    std::wstring trainFolder = TrainConfigManager::SanitizeFileName(cfg.name);
                    std::wstring trainDir = root + (cfg.category.empty() ? L"" : (L"\\" + cfg.category)) + L"\\" + trainFolder;
                    try { fs::create_directories(trainDir); } catch (...) {}
                    std::wstring trainFile = trainDir + L"\\" + cfg.id + L".train";
                    TrainConfigManager::SaveTrainConfig(trainFile, cfg);

                    std::wstring oldDir = fs::path(cur.filePath).parent_path().wstring();
                    std::wstring oldBinding = oldDir + L"\\" + cur.id + L".binding";
                    std::wstring newBinding = trainDir + L"\\" + cfg.id + L".binding";
                    if (fs::exists(oldBinding))
                    {
                        try { fs::copy_file(oldBinding, newBinding, fs::copy_options::overwrite_existing); } catch (...) {}
                    }

                    TrainConfigManager::ScanTrainConfigs();
                    pState->RefreshCategoryOrder();
                    pState->selectedCategory = cfg.category;
                    for (size_t c = 0; c < TrainConfigManager::g_LoadedConfigsCache.size(); ++c)
                    {
                        if (TrainConfigManager::g_LoadedConfigsCache[c].id == cfg.id)
                        {
                            pState->selectedConfigIdx = (int)c;
                            pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[c];
                            SyncBlueprintEditsFromConfig(pState);
                            pState->PopulateFieldsFromActiveConfig();
                            break;
                        }
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                }
            }
        }
    }
    else if (cmd == 102) // Cut Train
    {
        if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
        {
            pState->clipboardOp = StudioDlgState::CLIP_CUT;
            pState->clipIsTrain = true;
            pState->clipSourcePath = pState->treeItems[itemIdx].fullPath;
            pState->clipName = pState->treeItems[itemIdx].name;
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
    else if (cmd == 103) // Copy Train
    {
        if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
        {
            pState->clipboardOp = StudioDlgState::CLIP_COPY;
            pState->clipIsTrain = true;
            pState->clipSourcePath = pState->treeItems[itemIdx].fullPath;
            pState->clipName = pState->treeItems[itemIdx].name;
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
    else if (cmd == 104) // Rename Train (F2)
    {
        if (pState->selectedConfigIdx >= 0 && pState->selectedConfigIdx < (int)TrainConfigManager::g_LoadedConfigsCache.size())
        {
            auto& cfg = TrainConfigManager::g_LoadedConfigsCache[pState->selectedConfigIdx];
            std::wstring newName;
            if (ShowStudioPrompt(hWnd, L"Rename Train Blueprint", L"Enter new train name:", cfg.name, newName))
            {
                if (!newName.empty() && newName != cfg.name)
                {
                    cfg.name = newName;
                    TrainConfigManager::SaveTrainConfig(cfg.filePath, cfg);
                    pState->activeConfig.name = newName;
                    TrainConfigManager::ScanTrainConfigs();
                    InvalidateRect(hWnd, NULL, FALSE);
                }
            }
        }
    }
    else if (cmd == 105) // Delete Train (Del)
    {
        if (pState->selectedConfigIdx >= 0 && pState->selectedConfigIdx < (int)TrainConfigManager::g_LoadedConfigsCache.size())
        {
            const auto& cur = TrainConfigManager::g_LoadedConfigsCache[pState->selectedConfigIdx];
            int res = ShowModernMessageBox(hWnd, (L"Are you sure you want to permanently delete train blueprint '" + cur.name + L"'?").c_str(), L"Delete Blueprint", MB_YESNO | MB_ICONWARNING);
            if (res == IDYES)
            {
                try
                {
                    fs::path p(cur.filePath);
                    if (p.has_parent_path() && p.parent_path() != fs::path(root))
                    {
                        fs::remove_all(p.parent_path());
                    }
                    else
                    {
                        fs::remove(p);
                    }
                }
                catch (...) {}
                TrainConfigManager::ScanTrainConfigs();
                pState->selectedConfigIdx = -1;
                if (!TrainConfigManager::g_LoadedConfigsCache.empty())
                {
                    pState->selectedConfigIdx = 0;
                    pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[0];
                    SyncBlueprintEditsFromConfig(pState);
                    pState->selectedCategory = pState->activeConfig.category;
                    pState->PopulateFieldsFromActiveConfig();
                }
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }
    }
    else if (cmd == 106) // Reveal Train on Disk
    {
        if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
        {
            ShellExecuteW(NULL, L"open", pState->treeItems[itemIdx].fullPath.c_str(), NULL, NULL, SW_SHOWNORMAL);
        }
    }
    else if (cmd == 201 || cmd == 301) // New Train Blueprint
    {
        std::wstring cat = pState->selectedCategory;
        std::wstring newID;
        if (ShowStudioPrompt(hWnd, L"New Train Blueprint", L"Enter unique Train ID (no spaces):", L"", newID))
        {
            if (!newID.empty())
            {
                std::replace(newID.begin(), newID.end(), L' ', L'_');
                TrainConfigManager::TrainConfig cfg;
                cfg.id = newID;
                cfg.name = newID;
                cfg.category = cat;
                cfg.minLength = 12;
                cfg.maxLength = 12;
                std::wstring trainDir = root + (cat.empty() ? L"" : (L"\\" + cat)) + L"\\" + newID;
                try { fs::create_directories(trainDir); } catch (...) {}
                std::wstring trainFile = trainDir + L"\\" + newID + L".train";
                TrainConfigManager::SaveTrainConfig(trainFile, cfg);
                TrainConfigManager::ScanTrainConfigs();
                pState->RefreshCategoryOrder();
                pState->selectedCategory = cat;
                for (size_t c = 0; c < TrainConfigManager::g_LoadedConfigsCache.size(); ++c)
                {
                    if (TrainConfigManager::g_LoadedConfigsCache[c].id == newID)
                    {
                        pState->selectedConfigIdx = (int)c;
                        pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[c];
                        SyncBlueprintEditsFromConfig(pState);
                        pState->PopulateFieldsFromActiveConfig();
                        break;
                    }
                }
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }
    }
    else if (cmd == 202 || cmd == 302) // New Subfolder / New Folder
    {
        std::wstring parentCat = (cmd == 202 && itemIdx >= 0 && itemIdx < (int)pState->treeItems.size()) ? pState->treeItems[itemIdx].category : pState->selectedCategory;
        std::wstring newName;
        std::wstring promptMsg = parentCat.empty() ? L"Enter new top-level folder name:" : (L"Enter new subfolder name under '" + parentCat + L"':");
        if (ShowStudioPrompt(hWnd, L"New Folder", promptMsg.c_str(), L"", newName))
        {
            if (!newName.empty())
            {
                std::replace(newName.begin(), newName.end(), L'/', L'\\');
                std::wstring fullRel = parentCat.empty() ? newName : (parentCat + L"\\" + newName);
                std::wstring folderDir = root + L"\\" + fullRel;
                try { fs::create_directories(folderDir); } catch (...) {}
                TrainConfigManager::ScanTrainConfigs();
                pState->RefreshCategoryOrder();
                pState->selectedCategory = fullRel;
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }
    }
    else if (cmd == 203) // Cut Folder
    {
        if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
        {
            pState->clipboardOp = StudioDlgState::CLIP_CUT;
            pState->clipIsTrain = false;
            pState->clipSourcePath = pState->treeItems[itemIdx].fullPath;
            pState->clipName = pState->treeItems[itemIdx].name;
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
    else if (cmd == 204) // Copy Folder
    {
        if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
        {
            pState->clipboardOp = StudioDlgState::CLIP_COPY;
            pState->clipIsTrain = false;
            pState->clipSourcePath = pState->treeItems[itemIdx].fullPath;
            pState->clipName = pState->treeItems[itemIdx].name;
            InvalidateRect(hWnd, NULL, FALSE);
        }
    }
    else if (cmd == 205 || cmd == 303) // Paste
    {
        std::wstring targetCat = (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size()) ? pState->treeItems[itemIdx].category : pState->selectedCategory;
        ExecuteTreePaste(hWnd, pState, targetCat);
    }
    else if (cmd == 206) // Rename Folder
    {
        if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
        {
            const auto& item = pState->treeItems[itemIdx];
            std::wstring oldLeaf = item.name;
            std::wstring newLeaf;
            if (ShowStudioPrompt(hWnd, L"Rename Folder", L"Enter new folder name:", oldLeaf, newLeaf))
            {
                if (!newLeaf.empty() && newLeaf != oldLeaf)
                {
                    std::replace(newLeaf.begin(), newLeaf.end(), L'/', L'\\');
                    size_t lastSlash = item.category.rfind(L'\\');
                    std::wstring newCat = (lastSlash != std::wstring::npos) ? (item.category.substr(0, lastSlash + 1) + newLeaf) : newLeaf;
                    std::wstring oldDir = root + L"\\" + item.category;
                    std::wstring newDir = root + L"\\" + newCat;
                    try { fs::rename(oldDir, newDir); } catch (...) {}
                    TrainConfigManager::ScanTrainConfigs();
                    pState->RefreshCategoryOrder();
                    pState->selectedCategory = newCat;
                    InvalidateRect(hWnd, NULL, FALSE);
                }
            }
        }
    }
    else if (cmd == 207) // Delete Folder
    {
        if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
        {
            const auto& item = pState->treeItems[itemIdx];
            int res = ShowModernMessageBox(hWnd, (L"Are you sure you want to permanently delete folder '" + item.category + L"' and all blueprints/subfolders within it?").c_str(), L"Delete Folder", MB_YESNO | MB_ICONWARNING);
            if (res == IDYES)
            {
                try { fs::remove_all(item.fullPath); } catch (...) {}
                TrainConfigManager::ScanTrainConfigs();
                pState->RefreshCategoryOrder();
                pState->selectedCategory.clear();
                pState->selectedConfigIdx = -1;
                if (!TrainConfigManager::g_LoadedConfigsCache.empty())
                {
                    pState->selectedConfigIdx = 0;
                    pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[0];
                    SyncBlueprintEditsFromConfig(pState);
                    pState->selectedCategory = pState->activeConfig.category;
                    pState->PopulateFieldsFromActiveConfig();
                }
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }
    }
    else if (cmd == 208 || cmd == 307) // Open in Windows Explorer
    {
        std::wstring target = (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size()) ? pState->treeItems[itemIdx].fullPath : root;
        ShellExecuteW(NULL, L"open", target.c_str(), NULL, NULL, SW_SHOWNORMAL);
    }
    else if (cmd == 304) // Expand All
    {
        pState->collapsedCategories.clear();
        InvalidateRect(hWnd, NULL, FALSE);
    }
    else if (cmd == 305) // Collapse All
    {
        for (const auto& c : pState->categoryOrder)
        {
            pState->collapsedCategories.insert(c);
        }
        InvalidateRect(hWnd, NULL, FALSE);
    }
    else if (cmd == 306) // Rescan from Disk
    {
        TrainConfigManager::ScanTrainConfigs();
        pState->RefreshCategoryOrder();
        InvalidateRect(hWnd, NULL, FALSE);
    }
}

// ------------------------------------------------------------------------------------------------
// Studio Window Proc
// ------------------------------------------------------------------------------------------------

static LRESULT CALLBACK TrainConfigStudioWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    StudioDlgState* pState = (StudioDlgState*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);

    switch (uMsg)
    {
    case WM_NCCREATE:
    {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lParam;
        pState = (StudioDlgState*)cs->lpCreateParams;
        pState->hWnd = hWnd;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pState);
        return TRUE;
    }

    case WM_NCCALCSIZE:
    {
        if (wParam)
        {
            NCCALCSIZE_PARAMS* pParams = (NCCALCSIZE_PARAMS*)lParam;
            if (IsZoomed(hWnd))
            {
                HMONITOR hMonitor = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
                if (hMonitor)
                {
                    MONITORINFO mi = { sizeof(mi) };
                    if (GetMonitorInfoW(hMonitor, &mi))
                    {
                        pParams->rgrc[0] = mi.rcWork;
                    }
                }
            }
            return 0;
        }
        break;
    }

    case WM_NCPAINT:
        return 0;

    case WM_NCACTIVATE:
        return TRUE;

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
                LRESULT hit = SendMessageW(pState->hTitleBar, WM_NCHITTEST, 0, lParam);
                if (hit == HTTRANSPARENT)
                {
                    return HTCAPTION;
                }
            }
        }

        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }

    case WM_SIZE:
    {
        int w = LOWORD(lParam);
        int h = HIWORD(lParam);
        if (pState && pState->hTitleBar && IsWindow(pState->hTitleBar))
        {
            SetWindowPos(pState->hTitleBar, NULL, 0, 0, w, 66, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_NOCOPYBITS);
            InvalidateRect(pState->hTitleBar, NULL, FALSE);
            UpdateWindow(pState->hTitleBar);
        }
        InvalidateRect(hWnd, NULL, FALSE);
        UpdateWindow(hWnd);
        return 0;
    }

    case WM_CREATE:
    {
        pState->hFontTitle = CreateFontW(-MulDiv(13, GetDpiForSystem(), 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Display");
        pState->hFontMain = CreateFontW(-MulDiv(10, GetDpiForSystem(), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");
        pState->hFontBold = CreateFontW(-MulDiv(10, GetDpiForSystem(), 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Text");
        pState->hFontSmall = CreateFontW(-MulDiv(9, GetDpiForSystem(), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Small");
        pState->hFontBadge = CreateFontW(-MulDiv(8, GetDpiForSystem(), 72), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Variable Small");
        pState->hFontIcon = CreateFontW(-MulDiv(14, GetDpiForSystem(), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons");
        pState->hFontIconSmall = CreateFontW(-MulDiv(11, GetDpiForSystem(), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe Fluent Icons");

        RECT rcClient;
        GetClientRect(hWnd, &rcClient);
        int w = rcClient.right > 0 ? rcClient.right : 1140;

        std::vector<TitleBarTabItem> studioTabs = {
            { L"\xE7C0", L"Train Blueprints" },
            { L"\xE8EC", L"Rolling Stock Bindings" }
        };

        pState->hTitleBar = CreateCustomTitleBarEx(
            hWnd,
            GetModuleHandleW(NULL),
            0, 0, w, 66,
            30001,
            L"Train Config Studio - TrainSim Consist Builder",
            studioTabs
        );

        if (pState->hTitleBar)
        {
            CustomTitleBar_SetDarkMode(pState->hTitleBar, TRUE);
            CustomTitleBar_SetActiveTab(pState->hTitleBar, pState->activeTab);
        }

        TrainConfigManager::ScanTrainConfigs();
        pState->RefreshCategoryOrder();
        if (!pState->categoryOrder.empty())
        {
            pState->selectedCategory = pState->categoryOrder[0];
            pState->selectedConfigIdx = -1;
            for (size_t i = 0; i < TrainConfigManager::g_LoadedConfigsCache.size(); ++i)
            {
                if (TrainConfigManager::g_LoadedConfigsCache[i].category == pState->selectedCategory)
                {
                    pState->selectedConfigIdx = (int)i;
                    pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[i];
                    SyncBlueprintEditsFromConfig(pState);
                    TrainConfigManager::LoadTrainBinding(pState->activeConfig, pState->activeBinding);
                    break;
                }
            }
        }
        else
        {
            pState->selectedConfigIdx = -1;
            pState->selectedCategory = L"";
            pState->activeConfig = TrainConfigManager::TrainConfig();
            SyncBlueprintEditsFromConfig(pState);
            pState->activeBinding = TrainConfigManager::TrainBinding();
        }

        // Create the 7 in-place blueprint editor controls
        // All controls use ES_LEFT with ES_AUTOHSCROLL for proper viewing and scrolling without glitching.
        const DWORD dwTextStyle = WS_CHILD | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | ES_MULTILINE | ES_LEFT | WS_TABSTOP;
        const DWORD dwNumStyle  = WS_CHILD | WS_CLIPSIBLINGS | ES_AUTOHSCROLL | ES_MULTILINE | ES_LEFT | WS_TABSTOP;
        HINSTANCE hInst = GetModuleHandleW(NULL);

        pState->hEditBpName     = CreateWindowExW(0, L"EDIT", L"", dwTextStyle, 0, 0, 0, 0, hWnd, (HMENU)4001, hInst, NULL);
        pState->hEditBpId       = CreateWindowExW(0, L"EDIT", L"", dwTextStyle, 0, 0, 0, 0, hWnd, (HMENU)4002, hInst, NULL);
        pState->hEditBpType     = CreateWindowExW(0, L"EDIT", L"", dwTextStyle, 0, 0, 0, 0, hWnd, (HMENU)4003, hInst, NULL);
        pState->hEditBpCategory = CreateWindowExW(0, L"EDIT", L"", dwTextStyle, 0, 0, 0, 0, hWnd, (HMENU)4004, hInst, NULL);
        pState->hEditBpSpeed    = CreateWindowExW(0, L"EDIT", L"", dwNumStyle,  0, 0, 0, 0, hWnd, (HMENU)4005, hInst, NULL);
        pState->hEditBpPerf     = CreateWindowExW(0, L"EDIT", L"", dwNumStyle,  0, 0, 0, 0, hWnd, (HMENU)4006, hInst, NULL);
        pState->hEditBpDesc     = CreateWindowExW(0, L"EDIT", L"", dwTextStyle, 0, 0, 0, 0, hWnd, (HMENU)4007, hInst, NULL);

        HWND edits[] = { pState->hEditBpName, pState->hEditBpId, pState->hEditBpType, pState->hEditBpCategory, pState->hEditBpSpeed, pState->hEditBpPerf, pState->hEditBpDesc };
        for (HWND hEd : edits)
        {
            if (hEd)
            {
                SendMessageW(hEd, WM_SETFONT, (WPARAM)pState->hFontMain, TRUE);
                SendMessageW(hEd, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(9, 9));
            }
        }

        ModernEdit_Attach(pState->hEditBpName, false, true, false, false);
        ModernEdit_Attach(pState->hEditBpId, false, true, false, false);
        ModernEdit_Attach(pState->hEditBpType, false, true, false, false);
        ModernEdit_Attach(pState->hEditBpCategory, false, true, false, false);
        ModernEdit_Attach(pState->hEditBpSpeed, true, true, false, false);
        ModernEdit_Attach(pState->hEditBpPerf, true, true, true, false);
        ModernEdit_Attach(pState->hEditBpDesc, false, true, false, false);

        SendMessageW(pState->hEditBpName, EM_SETCUEBANNER, TRUE, (LPARAM)L"Enter Train Name...");
        SendMessageW(pState->hEditBpId, EM_SETCUEBANNER, TRUE, (LPARAM)L"Enter Unique ID...");
        SendMessageW(pState->hEditBpType, EM_SETCUEBANNER, TRUE, (LPARAM)L"e.g. Electric / Diesel / EMU");
        SendMessageW(pState->hEditBpCategory, EM_SETCUEBANNER, TRUE, (LPARAM)L"e.g. Express / Freight");
        SendMessageW(pState->hEditBpSpeed, EM_SETCUEBANNER, TRUE, (LPARAM)L"e.g. 130");
        SendMessageW(pState->hEditBpPerf, EM_SETCUEBANNER, TRUE, (LPARAM)L"e.g. 1.00");
        SendMessageW(pState->hEditBpDesc, EM_SETCUEBANNER, TRUE, (LPARAM)L"Enter train description, rake details or operational notes...");

        SyncBlueprintEditsFromConfig(pState);

        return 0;
    }

    case WM_ERASEBKGND:
        return TRUE;
    case WM_CTLCOLOREDIT:
    {
        return ModernEdit_OnCtlColor((HDC)wParam, (HWND)lParam);
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right, h = rc.bottom;

        HDC hdcMem = CreateCompatibleDC(hdc);
        HBITMAP hbm = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP holdBmp = (HBITMAP)SelectObject(hdcMem, hbm);

        HBRUSH hbrBg = CreateSolidBrush(PoolTheme::GutterBackground);
        FillRect(hdcMem, &rc, hbrBg);
        DeleteObject(hbrBg);

        pState->clickControls.clear();
        pState->categoryCardHits.clear();
        pState->bpPoolCardHits.clear();
        pState->bindingPoolCardHits.clear();
        pState->bindingUnitChipHits.clear();
        pState->bindingUnitsBoxHits.clear();

        // 1. Toolbar Ribbon (Y = 66 to 112)
        int toolbarY = 66;
        int toolbarH = 46;
        RECT rcToolbar = { 0, toolbarY, w, toolbarY + toolbarH };
        HBRUSH hbrTb = CreateSolidBrush(PoolTheme::ToolbarBackground);
        FillRect(hdcMem, &rcToolbar, hbrTb);
        DeleteObject(hbrTb);

        HPEN hPenLine = CreatePen(PS_SOLID, 1, RGB(78, 32, 38));
        HPEN holdPen = (HPEN)SelectObject(hdcMem, hPenLine);
        MoveToEx(hdcMem, 0, toolbarY + toolbarH, NULL);
        LineTo(hdcMem, w, toolbarY + toolbarH);
        SelectObject(hdcMem, holdPen);
        DeleteObject(hPenLine);

        // Ribbon Icon & Summary Info
        SelectObject(hdcMem, pState->hFontIcon);
        SetBkMode(hdcMem, TRANSPARENT);
        SetTextColor(hdcMem, RGB(255, 200, 210));
        RECT rcRibbonIcon = { 20, toolbarY, 44, toolbarY + toolbarH };
        const wchar_t* rIcon = (pState->activeTab == 0) ? L"\xE7C0" : L"\xE8EC";
        DrawTextW(hdcMem, rIcon, -1, &rcRibbonIcon, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        SelectObject(hdcMem, pState->hFontBold);
        SetTextColor(hdcMem, RGB(245, 245, 245));
        RECT rcRibbonText = { 48, toolbarY, w - 24, toolbarY + toolbarH };
        std::wstring rText = L"";
        if (pState->activeTab == 0)
        {
            rText = L"Train Blueprint Studio";
            if (!pState->selectedCategory.empty())
            {
                rText += L"  •  Folder: " + pState->selectedCategory;
            }
            if (pState->selectedConfigIdx >= 0 && !pState->activeConfig.name.empty())
            {
                rText += L"  •  " + pState->activeConfig.name;
                if (pState->activeConfig.maxSpeedKmph > 0) rText += L"  •  " + std::to_wstring((int)pState->activeConfig.maxSpeedKmph) + L" km/h";
                rText += L"  •  " + std::to_wstring(pState->activeConfig.pools.size()) + L" Pools";
            }
        }
        else
        {
            rText = L"Rolling Stock Bindings";
            if (!pState->selectedCategory.empty())
            {
                rText += L"  •  Folder: " + pState->selectedCategory;
            }
            if (pState->selectedConfigIdx >= 0 && !pState->activeConfig.name.empty())
            {
                rText += L"  •  " + pState->activeConfig.name;
                if (!pState->activeConfig.id.empty()) rText += L" (" + pState->activeConfig.id + L")";
            }
        }
        DrawTextW(hdcMem, rText.c_str(), -1, &rcRibbonText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

        int topY = toolbarY + toolbarH; // 112px below ribbon

        // =========================================================================
        // UNIFIED LEFT SIDEBAR (Shared across both Tab 0 and Tab 1)
        // =========================================================================
        int sidebarW = pState->sidebarWidth;
        RECT rcSidebar = { 0, topY, sidebarW, h };
        HBRUSH hbrSide = CreateSolidBrush(StudioTheme::SidebarBg);
        FillRect(hdcMem, &rcSidebar, hbrSide);
        DeleteObject(hbrSide);

            // Splitter Bar (clean double-line splitter)
            int splitterW = 6;
            pState->rcSplitter = { sidebarW, topY, sidebarW + splitterW, h };
            HBRUSH hbrSplitter = CreateSolidBrush(StudioTheme::SidebarBg);
            FillRect(hdcMem, &pState->rcSplitter, hbrSplitter);
            DeleteObject(hbrSplitter);

            COLORREF clrSplitter = pState->isDraggingSplitter ? RGB(0, 160, 255) : StudioTheme::CardBorder;
            HPEN hPenSplitter = CreatePen(PS_SOLID, 1, clrSplitter);
            HPEN hOldP3 = (HPEN)SelectObject(hdcMem, hPenSplitter);

            // Left line of the splitter
            MoveToEx(hdcMem, pState->rcSplitter.left, pState->rcSplitter.top, NULL);
            LineTo(hdcMem, pState->rcSplitter.left, pState->rcSplitter.bottom);

            // Right line of the splitter
            MoveToEx(hdcMem, pState->rcSplitter.right - 1, pState->rcSplitter.top, NULL);
            LineTo(hdcMem, pState->rcSplitter.right - 1, pState->rcSplitter.bottom);

            SelectObject(hdcMem, hOldP3);
            DeleteObject(hPenSplitter);

            // 1. Sidebar Toolbar ([+ Train], [+ Folder], [Expand/Collapse], [Sync], [Explorer])
            int tbY = topY + 10;
            int btnH = 28;
            int curX = 8;

            // [+ Train]
            RECT rcNewTrain = { curX, tbY, curX + 76, tbY + btnH };
            ClickControl ccNewTrain = { ClickControl::BTN_NEW_BLUEPRINT, rcNewTrain };
            int idxNewTrain = (int)pState->clickControls.size();
            pState->clickControls.push_back(ccNewTrain);
            DrawModernBtn(hdcMem, rcNewTrain, L"Train", pState->hoveredControlIdx == idxNewTrain, pState->pressedControlIdx == idxNewTrain, true, pState->hFontBold, pState->hFontIconSmall, L"\xE710");
            curX += 80;

            // [+ Folder]
            RECT rcNewFolder = { curX, tbY, curX + 80, tbY + btnH };
            ClickControl ccNewFolder = { ClickControl::BTN_NEW_CATEGORY, rcNewFolder };
            int idxNewFolder = (int)pState->clickControls.size();
            pState->clickControls.push_back(ccNewFolder);
            DrawModernBtn(hdcMem, rcNewFolder, L"Folder", pState->hoveredControlIdx == idxNewFolder, pState->pressedControlIdx == idxNewFolder, false, pState->hFontBold, pState->hFontIconSmall, L"\xE8F4");
            curX += 84;

            // [Expand / Collapse All]
            RECT rcToggleAll = { curX, tbY, curX + 30, tbY + btnH };
            ClickControl ccToggleAll = { ClickControl::BTN_TREE_TOGGLE_ALL, rcToggleAll };
            int idxToggleAll = (int)pState->clickControls.size();
            pState->clickControls.push_back(ccToggleAll);
            DrawModernBtn(hdcMem, rcToggleAll, L"", pState->hoveredControlIdx == idxToggleAll, pState->pressedControlIdx == idxToggleAll, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE8D5");
            curX += 34;

            // [Sync / Rescan]
            RECT rcRescan = { curX, tbY, curX + 30, tbY + btnH };
            ClickControl ccRescan = { ClickControl::BTN_RESCAN, rcRescan };
            int idxRescan = (int)pState->clickControls.size();
            pState->clickControls.push_back(ccRescan);
            DrawModernBtn(hdcMem, rcRescan, L"", pState->hoveredControlIdx == idxRescan, pState->pressedControlIdx == idxRescan, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE72C");
            curX += 34;

            // [Open Explorer]
            RECT rcExplorer = { curX, tbY, curX + 30, tbY + btnH };
            ClickControl ccExplorer = { ClickControl::BTN_OPEN_FOLDER, rcExplorer };
            int idxExplorer = (int)pState->clickControls.size();
            pState->clickControls.push_back(ccExplorer);
            DrawModernBtn(hdcMem, rcExplorer, L"", pState->hoveredControlIdx == idxExplorer, pState->pressedControlIdx == idxExplorer, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE838");

            // 2. Sandboxed Tree Explorer
            BuildTreeExplorer(pState);

            int contentY = tbY + btnH + 10;
            int contentH = h - contentY;
            RECT rcSidebarClip = { 0, contentY, sidebarW, h };

            int rowH = 28;
            int totalTreeH = (int)pState->treeItems.size() * rowH + 20;
            pState->totalSidebarH = totalTreeH;

            RECT rcSidebarScroll = { sidebarW - 10, contentY + 2, sidebarW - 2, h - 2 };
            pState->m_sidebarScroll.SetBounds(rcSidebarScroll);
            pState->m_sidebarScroll.SetRange(0, (std::max)(0, totalTreeH - 1), contentH);
            pState->sidebarScrollY = pState->m_sidebarScroll.GetPos();

            HRGN hRgnSidebarClip = CreateRectRgn(rcSidebarClip.left, rcSidebarClip.top, rcSidebarClip.right, rcSidebarClip.bottom);
            SelectClipRgn(hdcMem, hRgnSidebarClip);

            if (pState->treeItems.empty())
            {
                SelectObject(hdcMem, pState->hFontSmall);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcEmpty = { 20, contentY + 30, sidebarW - 20, contentY + 160 };
                DrawTextW(hdcMem, L"No train blueprints found.\n\nClick [+ Train] or [+ Folder] above to start organizing.", -1, &rcEmpty, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
            }
            else
            {
                int itemY = contentY - pState->sidebarScrollY + 4;
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    auto& item = pState->treeItems[i];
                    item.rcRow = { 6, itemY, sidebarW - 12, itemY + rowH - 2 };

                    if (item.rcRow.bottom >= contentY && item.rcRow.top <= h)
                    {
                        bool isDropTarget = (pState->isTreeDragging && pState->dropTargetTreeFolderIdx == (int)i);
                        COLORREF bgRow = item.isSelected ? StudioTheme::AccentBlue : (isDropTarget ? RGB(50, 75, 110) : (pState->hoveredTreeItemIdx == (int)i ? RGB(36, 38, 44) : RGB(22, 22, 25)));
                        COLORREF bdrRow = item.isSelected ? StudioTheme::AccentBlue : (isDropTarget ? StudioTheme::AccentHover : (item.isCut ? RGB(140, 140, 60) : StudioTheme::CardBorder));

                        HBRUSH hbrRow = CreateSolidBrush(bgRow);
                        HPEN hpenRow = CreatePen(item.isCut ? PS_DOT : PS_SOLID, 1, bdrRow);
                        HGDIOBJ holdB = SelectObject(hdcMem, hbrRow);
                        HGDIOBJ holdP = SelectObject(hdcMem, hpenRow);
                        RoundRect(hdcMem, item.rcRow.left, item.rcRow.top, item.rcRow.right, item.rcRow.bottom, 4, 4);
                        SelectObject(hdcMem, holdB);
                        SelectObject(hdcMem, holdP);
                        DeleteObject(hbrRow);
                        DeleteObject(hpenRow);

                        int indentX = item.rcRow.left + item.depth * 14 + 4;

                        if (item.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER)
                        {
                            RECT rcChev = { indentX, item.rcRow.top, indentX + 16, item.rcRow.bottom };
                            item.rcChevron = rcChev;
                            ClickControl ccChev = { ClickControl::TREE_CHEVRON_CLICK, rcChev, (int)i, -1, item.category };
                            int idxChev = (int)pState->clickControls.size();
                            pState->clickControls.push_back(ccChev);

                            // Approach A: Seamless Tree Chevron drawn directly on row background
                            bool isChevHover = (pState->hoveredControlIdx == idxChev);
                            COLORREF triCol = item.isSelected ? RGB(255, 255, 255) : (isChevHover ? RGB(255, 255, 255) : RGB(175, 180, 190));

                            if (isChevHover)
                            {
                                COLORREF chevBg = item.isSelected ? RGB(20, 120, 205) : RGB(52, 54, 62);
                                HBRUSH hbrChev = CreateSolidBrush(chevBg);
                                HGDIOBJ holdBC = SelectObject(hdcMem, hbrChev);
                                HPEN hpenNone = (HPEN)GetStockObject(NULL_PEN);
                                HGDIOBJ holdPC = SelectObject(hdcMem, hpenNone);
                                RoundRect(hdcMem, rcChev.left + 1, rcChev.top + 5, rcChev.right - 1, rcChev.bottom - 5, 4, 4);
                                SelectObject(hdcMem, holdBC);
                                SelectObject(hdcMem, holdPC);
                                DeleteObject(hbrChev);
                            }

                            int midX = (rcChev.left + rcChev.right) / 2;
                            int midY = (rcChev.top + rcChev.bottom) / 2;
                            HBRUSH hbrTri = CreateSolidBrush(triCol);
                            HPEN hpenTri = CreatePen(PS_SOLID, 1, triCol);
                            HGDIOBJ holdBT = SelectObject(hdcMem, hbrTri);
                            HGDIOBJ holdPT = SelectObject(hdcMem, hpenTri);

                            if (item.isExpanded)
                            {
                                // Down arrow (▼)
                                POINT pts[3] = { { midX - 4, midY - 2 }, { midX + 4, midY - 2 }, { midX, midY + 3 } };
                                Polygon(hdcMem, pts, 3);
                            }
                            else
                            {
                                // Right arrow (▶)
                                POINT pts[3] = { { midX - 2, midY - 4 }, { midX - 2, midY + 4 }, { midX + 3, midY } };
                                Polygon(hdcMem, pts, 3);
                            }

                            SelectObject(hdcMem, holdBT);
                            SelectObject(hdcMem, holdPT);
                            DeleteObject(hbrTri);
                            DeleteObject(hpenTri);

                            SelectObject(hdcMem, pState->hFontIconSmall);
                            SetTextColor(hdcMem, item.isSelected ? RGB(255, 255, 255) : RGB(225, 185, 75));
                            RECT rcIcon = { indentX + 18, item.rcRow.top, indentX + 36, item.rcRow.bottom };
                            DrawTextW(hdcMem, L"\xE8B7", -1, &rcIcon, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                            SelectObject(hdcMem, pState->hFontBold);
                            SetTextColor(hdcMem, item.isSelected ? RGB(255, 255, 255) : (item.isCut ? RGB(160, 160, 160) : StudioTheme::TextPrimary));
                            RECT rcName = { indentX + 38, item.rcRow.top, item.rcRow.right - 34, item.rcRow.bottom };
                            DrawTextW(hdcMem, item.name.c_str(), -1, &rcName, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

                            if (item.trainCount > 0)
                            {
                                SelectObject(hdcMem, pState->hFontSmall);
                                SetTextColor(hdcMem, item.isSelected ? RGB(220, 235, 255) : StudioTheme::TextMuted);
                                RECT rcCnt = { item.rcRow.right - 32, item.rcRow.top, item.rcRow.right - 4, item.rcRow.bottom };
                                DrawTextW(hdcMem, std::to_wstring(item.trainCount).c_str(), -1, &rcCnt, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                            }

                            RECT rcRowHit = { indentX + 16, item.rcRow.top, item.rcRow.right, item.rcRow.bottom };
                            ClickControl ccRow = { ClickControl::TREE_ROW_CLICK, rcRowHit, (int)i, -1, item.category };
                            pState->clickControls.push_back(ccRow);
                        }
                        else if (item.type == StudioDlgState::TreeExplorerItem::ITEM_TRAIN)
                        {
                            SelectObject(hdcMem, pState->hFontIconSmall);
                            SetTextColor(hdcMem, item.isSelected ? RGB(255, 255, 255) : RGB(80, 175, 250));
                            RECT rcIcon = { indentX + 10, item.rcRow.top, indentX + 28, item.rcRow.bottom };
                            DrawTextW(hdcMem, L"\xE7C0", -1, &rcIcon, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                            SelectObject(hdcMem, pState->hFontSmall);
                            SetTextColor(hdcMem, item.isSelected ? RGB(255, 255, 255) : (item.isCut ? RGB(160, 160, 160) : StudioTheme::TextPrimary));
                            RECT rcName = { indentX + 30, item.rcRow.top, item.rcRow.right - 54, item.rcRow.bottom };
                            DrawTextW(hdcMem, item.name.c_str(), -1, &rcName, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

                            if (item.configIndex >= 0 && item.configIndex < (int)TrainConfigManager::g_LoadedConfigsCache.size())
                            {
                                const auto& cfg = TrainConfigManager::g_LoadedConfigsCache[item.configIndex];
                                std::wstring badge = (cfg.minLength == cfg.maxLength) ? (std::to_wstring(cfg.minLength) + L"u") : (std::to_wstring(cfg.minLength) + L"-" + std::to_wstring(cfg.maxLength));
                                SelectObject(hdcMem, pState->hFontSmall);
                                SetTextColor(hdcMem, item.isSelected ? RGB(210, 230, 255) : StudioTheme::TextSecondary);
                                RECT rcBadge = { item.rcRow.right - 52, item.rcRow.top, item.rcRow.right - 4, item.rcRow.bottom };
                                DrawTextW(hdcMem, badge.c_str(), -1, &rcBadge, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                            }

                            ClickControl ccRow = { ClickControl::TREE_ROW_CLICK, item.rcRow, (int)i, item.configIndex, item.category };
                            pState->clickControls.push_back(ccRow);
                        }
                    }

                    itemY += rowH;
                }
            }

            SelectClipRgn(hdcMem, NULL);
            DeleteObject(hRgnSidebarClip);
            pState->m_sidebarScroll.Paint(hdcMem, CLR_INVALID, StudioTheme::SidebarBg);

            // =========================================================================
            // 3. Right Editor Area Logic
            // =========================================================================
            int editorX = sidebarW + splitterW + 24;
            int editorW = w - editorX - 24;

            if (pState->activeTab == 0)
            {
                // =========================================================================
                // TAB 0: TRAIN BLUEPRINTS EDITOR
                // =========================================================================
                int editorTop = topY + 1;
                int editorH = h - editorTop;

            RECT rcPageScroll = { w - 10, editorTop + 2, w - 2, h - 2 };
            pState->m_pageScroll.SetBounds(rcPageScroll);
            pState->m_pageScroll.SetRange(0, (std::max)(0, pState->totalPageH - 1), editorH);
            pState->pageScrollY = pState->m_pageScroll.GetPos();

            int edY = topY + 16 - pState->pageScrollY;

            RECT rcEditorClip = { editorX - 4, topY, w, h };
            HRGN hRgnEditorClip = CreateRectRgn(rcEditorClip.left, rcEditorClip.top, rcEditorClip.right, rcEditorClip.bottom);
            SelectClipRgn(hdcMem, hRgnEditorClip);

            if (pState->selectedCategory.empty())
            {
                // Condition 1: No Folder Selected or No Folders Exist -> BLANK / PLACEHOLDER
                pState->ShowEditorFields(false);

                SelectObject(hdcMem, pState->hFontIcon);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcIconPlace = { editorX, topY + 120, editorX + editorW, topY + 160 };
                DrawTextW(hdcMem, L"\xE838", -1, &rcIconPlace, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                SelectObject(hdcMem, pState->hFontTitle);
                SetTextColor(hdcMem, StudioTheme::TextSecondary);
                RECT rcTitlePlace = { editorX, topY + 165, editorX + editorW, topY + 195 };
                DrawTextW(hdcMem, L"No Folder Selected", -1, &rcTitlePlace, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                SelectObject(hdcMem, pState->hFontSmall);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcDescPlace = { editorX + 40, topY + 200, editorX + editorW - 40, topY + 260 };
                DrawTextW(hdcMem, L"Select or create a category folder on the left panel to begin creating and organizing train blueprints.", -1, &rcDescPlace, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
            }
            else if (pState->selectedConfigIdx < 0)
            {
                // Condition 2: Folder Selected, but No Train Blueprint Selected
                pState->ShowEditorFields(false);

                // Top Header with [+ New Train Blueprint] button
                SelectObject(hdcMem, pState->hFontTitle);
                SetTextColor(hdcMem, StudioTheme::TextPrimary);
                RECT rcHeader = { editorX, edY, editorX + editorW - 160, edY + 30 };
                std::wstring fldHdr = L"📁 Folder: " + pState->selectedCategory;
                DrawTextW(hdcMem, fldHdr.c_str(), -1, &rcHeader, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                // [+ New Train Blueprint]
                RECT rcNewTrainBtn = { editorX + editorW - 170, edY, editorX + editorW, edY + 32 };
                ClickControl ccNewTrain = { ClickControl::BTN_NEW_BLUEPRINT, rcNewTrainBtn };
                int idxNewTrain = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccNewTrain);
                DrawModernBtn(hdcMem, rcNewTrainBtn, L"New Train", pState->hoveredControlIdx == idxNewTrain, pState->pressedControlIdx == idxNewTrain, true, pState->hFontBold, pState->hFontIconSmall, L"\xE710");

                // Empty state inside folder
                SelectObject(hdcMem, pState->hFontIcon);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcIconPlace = { editorX, topY + 130, editorX + editorW, topY + 170 };
                DrawTextW(hdcMem, L"\xE7C0", -1, &rcIconPlace, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                SelectObject(hdcMem, pState->hFontTitle);
                SetTextColor(hdcMem, StudioTheme::TextSecondary);
                RECT rcTitlePlace = { editorX, topY + 175, editorX + editorW, topY + 205 };
                DrawTextW(hdcMem, L"No Train Blueprint Selected", -1, &rcTitlePlace, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                SelectObject(hdcMem, pState->hFontSmall);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcDescPlace = { editorX + 40, topY + 210, editorX + editorW - 40, topY + 270 };
                std::wstring subMsg = L"Click [+ New Train] above to create a new .train blueprint inside '" + pState->selectedCategory + L"', or select an existing blueprint from the left list.";
                DrawTextW(hdcMem, subMsg.c_str(), -1, &rcDescPlace, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
            }
            else
            {
                // Condition 3: Folder & Blueprint Selected -> FULL EDITOR
                pState->ShowEditorFields(true);

                // Top Header Row with Action Buttons
                SelectObject(hdcMem, pState->hFontTitle);
                SetTextColor(hdcMem, StudioTheme::TextPrimary);
                RECT rcHeader = { editorX, edY, editorX + 320, edY + 30 };
                DrawTextW(hdcMem, L"🚆 Train Blueprint Specification", -1, &rcHeader, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                // Top Action Buttons: [+ New Train] [Clone] [Delete]
                int rCurX = editorX + editorW - 280;
                int rBtnH = 30;

                RECT rcNewT = { rCurX, edY, rCurX + 110, edY + rBtnH };
                ClickControl ccNewT = { ClickControl::BTN_NEW_BLUEPRINT, rcNewT };
                int idxNewT = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccNewT);
                DrawModernBtn(hdcMem, rcNewT, L"New Train", pState->hoveredControlIdx == idxNewT, pState->pressedControlIdx == idxNewT, true, pState->hFontSmall, pState->hFontIconSmall, L"\xE710");
                rCurX += 116;

                RECT rcCloneT = { rCurX, edY, rCurX + 76, edY + rBtnH };
                ClickControl ccCloneT = { ClickControl::BTN_CLONE_BLUEPRINT, rcCloneT };
                int idxCloneT = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccCloneT);
                DrawModernBtn(hdcMem, rcCloneT, L"Clone", pState->hoveredControlIdx == idxCloneT, pState->pressedControlIdx == idxCloneT, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE8C8");
                rCurX += 82;

                RECT rcDelT = { rCurX, edY, rCurX + 80, edY + rBtnH };
                ClickControl ccDelT = { ClickControl::BTN_DELETE_BLUEPRINT, rcDelT };
                int idxDelT = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccDelT);
                DrawModernBtn(hdcMem, rcDelT, L"Delete", pState->hoveredControlIdx == idxDelT, pState->pressedControlIdx == idxDelT, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE74D");

                edY += 38;

                // Train Metadata Card
                int cardPad = 16;
                int fieldH = 32;
                int colGap = 20;
                int rowGap = 10;
                int labelW = 120;
                int cardH = cardPad * 2 + (fieldH * 4) + (rowGap * 3); // 190px

                RECT rcMetaCard = { editorX, edY, editorX + editorW, edY + cardH };
                HBRUSH hbrCard = CreateSolidBrush(StudioTheme::CardBg);
                HPEN hPenCard = CreatePen(PS_SOLID, 1, StudioTheme::CardBorder);
                SelectObject(hdcMem, hbrCard);
                SelectObject(hdcMem, hPenCard);
                RoundRect(hdcMem, rcMetaCard.left, rcMetaCard.top, rcMetaCard.right, rcMetaCard.bottom, 8, 8);
                DeleteObject(hbrCard);
                DeleteObject(hPenCard);

                // Labels & Positioning of Edit Controls
                int halfW = (editorW - (cardPad * 2) - colGap) / 2;
                int col1LabelX = editorX + cardPad;
                int col1ValX = col1LabelX + labelW + 8;
                int col1ValW = halfW - labelW - 8;

                int col2LabelX = col1LabelX + halfW + colGap;
                int col2ValX = col2LabelX + labelW + 8;
                int col2ValW = halfW - labelW - 8;

                int curRowY = edY + cardPad;

                auto drawStudioLabel = [&](const wchar_t* label, int lblX, int valX, int rowY) {
                    RECT rcLbl = { lblX, rowY, valX - 8, rowY + fieldH };
                    SelectObject(hdcMem, pState->hFontBold);
                    SetTextColor(hdcMem, StudioTheme::TextSecondary);
                    DrawTextW(hdcMem, label, -1, &rcLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                };

                auto positionEditField = [&](HWND hEd, int x, int y, int ew, int eh) {
                    if (!hEd) return;
                    if (y < topY || y + eh > h) {
                        ShowWindow(hEd, SW_HIDE);
                    } else {
                        SetWindowPos(hEd, NULL, x, y, ew, eh, SWP_NOZORDER | SWP_SHOWWINDOW | SWP_NOACTIVATE);
                    }
                };

                // Row 1: Train Name & Train ID
                drawStudioLabel(L"Train Name", col1LabelX, col1ValX, curRowY);
                positionEditField(pState->hEditBpName, col1ValX, curRowY, col1ValW, fieldH);
                drawStudioLabel(L"Train ID", col2LabelX, col2ValX, curRowY);
                positionEditField(pState->hEditBpId, col2ValX, curRowY, col2ValW, fieldH);

                curRowY += fieldH + rowGap;

                // Row 2: Type / Power & Category
                drawStudioLabel(L"Type / Power", col1LabelX, col1ValX, curRowY);
                positionEditField(pState->hEditBpType, col1ValX, curRowY, col1ValW, fieldH);
                drawStudioLabel(L"Category", col2LabelX, col2ValX, curRowY);
                positionEditField(pState->hEditBpCategory, col2ValX, curRowY, col2ValW, fieldH);

                curRowY += fieldH + rowGap;

                // Row 3: Speed Limit & Performance Factor
                drawStudioLabel(L"Speed Limit (km/h)", col1LabelX, col1ValX, curRowY);
                positionEditField(pState->hEditBpSpeed, col1ValX, curRowY, col1ValW, fieldH);
                drawStudioLabel(L"Performance Factor (%)", col2LabelX, col2ValX, curRowY);
                positionEditField(pState->hEditBpPerf, col2ValX, curRowY, col2ValW, fieldH);

                curRowY += fieldH + rowGap;

                // Row 4: Description (Full row width)
                int descValW = editorW - (cardPad * 2) - labelW - 8;
                drawStudioLabel(L"Description", col1LabelX, col1ValX, curRowY);
                positionEditField(pState->hEditBpDesc, col1ValX, curRowY, descValW, fieldH);

                edY += cardH + 16;

                // 4. Consist Sequence Order Flow Visualizer
                RECT rcSeqCard = { editorX, edY, editorX + editorW, edY + 68 };
                HBRUSH hbrSeq = CreateSolidBrush(StudioTheme::CardBg);
                HPEN hPenSeq = CreatePen(PS_SOLID, 1, StudioTheme::CardBorder);
                SelectObject(hdcMem, hbrSeq);
                SelectObject(hdcMem, hPenSeq);
                RoundRect(hdcMem, rcSeqCard.left, rcSeqCard.top, rcSeqCard.right, rcSeqCard.bottom, 6, 6);
                DeleteObject(hbrSeq);
                DeleteObject(hPenSeq);

                SelectObject(hdcMem, pState->hFontBold);
                SetTextColor(hdcMem, RGB(255, 200, 100));
                RECT rcSeqTitle = { rcSeqCard.left + 14, rcSeqCard.top + 6, rcSeqCard.left + 350, rcSeqCard.top + 24 };
                DrawTextW(hdcMem, L"🔗 Consist Sequence Order (Front ➔ Rear Formation)", -1, &rcSeqTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                int seqX = rcSeqCard.left + 14;
                int seqY = rcSeqCard.top + 32;
                if (pState->activeConfig.pools.empty())
                {
                    SelectObject(hdcMem, pState->hFontSmall);
                    SetTextColor(hdcMem, StudioTheme::TextMuted);
                    RECT rcEmptySeq = { seqX, seqY, rcSeqCard.right - 14, seqY + 24 };
                    DrawTextW(hdcMem, L"No pools defined yet. Click [+ Add Pool to Rake] below to add coaches and locomotives.", -1, &rcEmptySeq, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }
                else
                {
                    for (size_t s = 0; s < pState->activeConfig.pools.size(); ++s)
                    {
                        const auto& pool = pState->activeConfig.pools[s];
                        std::wstring chipText = std::to_wstring(s + 1) + L". " + pool.poolName;
                        SIZE szChip;
                        SelectObject(hdcMem, pState->hFontSmall);
                        GetTextExtentPoint32W(hdcMem, chipText.c_str(), (int)chipText.length(), &szChip);
                        int chipW = szChip.cx + 20;

                        if (seqX + chipW > rcSeqCard.right - 20)
                        {
                            std::wstring moreStr = L"+" + std::to_wstring(pState->activeConfig.pools.size() - s) + L" more";
                            RECT rcMore = { seqX, seqY, seqX + 60, seqY + 24 };
                            HBRUSH hbrM = CreateSolidBrush(StudioTheme::TagBg);
                            SelectObject(hdcMem, hbrM);
                            SelectObject(hdcMem, GetStockObject(NULL_PEN));
                            RoundRect(hdcMem, rcMore.left, rcMore.top, rcMore.right, rcMore.bottom, 4, 4);
                            DeleteObject(hbrM);
                            SetTextColor(hdcMem, StudioTheme::TextSecondary);
                            DrawTextW(hdcMem, moreStr.c_str(), -1, &rcMore, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            break;
                        }

                        RECT rcChip = { seqX, seqY, seqX + chipW, seqY + 24 };
                        HBRUSH hbrChip = CreateSolidBrush(RGB(38, 44, 54));
                        HPEN hPenChip = CreatePen(PS_SOLID, 1, RGB(60, 75, 95));
                        SelectObject(hdcMem, hbrChip);
                        SelectObject(hdcMem, hPenChip);
                        RoundRect(hdcMem, rcChip.left, rcChip.top, rcChip.right, rcChip.bottom, 4, 4);
                        DeleteObject(hbrChip);
                        DeleteObject(hPenChip);

                        SetTextColor(hdcMem, RGB(220, 235, 255));
                        DrawTextW(hdcMem, chipText.c_str(), -1, &rcChip, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                        seqX += chipW + 6;

                        if (s + 1 < pState->activeConfig.pools.size())
                        {
                            SelectObject(hdcMem, pState->hFontBold);
                            SetTextColor(hdcMem, StudioTheme::TextMuted);
                            RECT rcArr = { seqX, seqY, seqX + 14, seqY + 24 };
                            DrawTextW(hdcMem, L"➔", -1, &rcArr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                            seqX += 18;
                        }
                    }
                }

                edY += 80;

                // 5. Composition Pools Header & Action Buttons ([Save], [Configure Bindings], [+ Add Pool to Rake])
                SelectObject(hdcMem, pState->hFontBold);
                SetTextColor(hdcMem, StudioTheme::TextPrimary);
                RECT rcPoolHeader = { editorX, edY, editorX + 230, edY + 28 };
                DrawTextW(hdcMem, L"📦 Defined Composition Pools", -1, &rcPoolHeader, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                int btnRightX = editorX + editorW;
                RECT rcBtnAddPool = { btnRightX - 154, edY - 2, btnRightX, edY + 28 };
                ClickControl ccAddPool = { ClickControl::BTN_ADD_POOL_TO_RAKE, rcBtnAddPool };
                int idxAddPool = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccAddPool);
                DrawModernBtn(hdcMem, rcBtnAddPool, L"Add Pool to Rake", pState->hoveredControlIdx == idxAddPool, pState->pressedControlIdx == idxAddPool, true, pState->hFontMain, pState->hFontIconSmall, L"\xE710");

                btnRightX -= 162;
                RECT rcBtnSwitch = { btnRightX - 210, edY - 2, btnRightX, edY + 28 };
                ClickControl ccSwitch = { ClickControl::BTN_SWITCH_TO_BINDINGS, rcBtnSwitch };
                int idxSwitch = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccSwitch);
                DrawModernBtn(hdcMem, rcBtnSwitch, L"Configure Stock Bindings ➔", pState->hoveredControlIdx == idxSwitch, pState->pressedControlIdx == idxSwitch, false, pState->hFontMain, pState->hFontIconSmall, L"\xE71D");

                btnRightX -= 218;
                RECT rcBtnSave = { btnRightX - 180, edY - 2, btnRightX, edY + 28 };
                ClickControl ccSave = { ClickControl::BTN_SAVE_BLUEPRINT, rcBtnSave };
                int idxSave = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccSave);
                DrawModernBtn(hdcMem, rcBtnSave, L"Save .train Blueprint", pState->hoveredControlIdx == idxSave, pState->pressedControlIdx == idxSave, true, pState->hFontMain, pState->hFontIconSmall, L"\xE74E");

                edY += 36;

                // Total Units (Rake Boundary) Card - Placed above/before the first pool
                RECT rcTotalBar = { editorX, edY, editorX + editorW, edY + 44 };
                HBRUSH hbrTot = CreateSolidBrush(StudioTheme::CardBg);
                HPEN hPenTot = CreatePen(PS_SOLID, 1, StudioTheme::CardBorder);
                SelectObject(hdcMem, hbrTot);
                SelectObject(hdcMem, hPenTot);
                RoundRect(hdcMem, rcTotalBar.left, rcTotalBar.top, rcTotalBar.right, rcTotalBar.bottom, 6, 6);
                DeleteObject(hbrTot);
                DeleteObject(hPenTot);

                RECT rcTotTitle = { rcTotalBar.left + 14, rcTotalBar.top, rcTotalBar.left + 230, rcTotalBar.bottom };
                SelectObject(hdcMem, pState->hFontBold);
                SetTextColor(hdcMem, RGB(240, 240, 240));
                DrawTextW(hdcMem, L"Total Units (Rake Length):", -1, &rcTotTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                int totX = rcTotalBar.left + 230;
                int totSetY = rcTotalBar.top + 9;

                // Radio Button 1: [🔘 Fixed]
                RECT rcFixedRadio = { totX, totSetY, totX + 78, totSetY + 26 };
                ClickControl ccFixed = { ClickControl::BTN_TOTAL_MODE_FIXED, rcFixedRadio };
                int idxFixed = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccFixed);
                bool isFixedHover = (pState->hoveredControlIdx == idxFixed);

                // Draw radio pill container
                COLORREF rFixedBg = pState->isFixedUnits ? RGB(26, 42, 62) : (isFixedHover ? RGB(40, 40, 44) : RGB(30, 30, 34));
                COLORREF rFixedBdr = pState->isFixedUnits ? StudioTheme::AccentBlue : (isFixedHover ? RGB(85, 85, 90) : RGB(52, 52, 58));
                HBRUSH hbrFixedPill = CreateSolidBrush(rFixedBg);
                HPEN hpenFixedPill = CreatePen(PS_SOLID, 1, rFixedBdr);
                HGDIOBJ holdBrFP = SelectObject(hdcMem, hbrFixedPill);
                HGDIOBJ holdPenFP = SelectObject(hdcMem, hpenFixedPill);
                RoundRect(hdcMem, rcFixedRadio.left, rcFixedRadio.top, rcFixedRadio.right, rcFixedRadio.bottom, 6, 6);
                SelectObject(hdcMem, holdBrFP);
                SelectObject(hdcMem, holdPenFP);
                DeleteObject(hbrFixedPill);
                DeleteObject(hpenFixedPill);

                RECT rcCircFixed = { rcFixedRadio.left + 8, rcFixedRadio.top + 6, rcFixedRadio.left + 22, rcFixedRadio.top + 20 };
                DrawCustomRadioButton(hdcMem, rcCircFixed, pState->isFixedUnits, isFixedHover);

                RECT rcLblFixed = { rcFixedRadio.left + 26, rcFixedRadio.top, rcFixedRadio.right - 4, rcFixedRadio.bottom };
                SelectObject(hdcMem, pState->isFixedUnits ? pState->hFontBold : pState->hFontSmall);
                SetTextColor(hdcMem, pState->isFixedUnits ? RGB(255, 255, 255) : StudioTheme::TextSecondary);
                DrawTextW(hdcMem, L"Fixed", -1, &rcLblFixed, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                totX += 84;

                // Radio Button 2: [⚪ Range]
                RECT rcRangeRadio = { totX, totSetY, totX + 82, totSetY + 26 };
                ClickControl ccVar = { ClickControl::BTN_TOTAL_MODE_VARIABLE, rcRangeRadio };
                int idxVar = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccVar);
                bool isRangeHover = (pState->hoveredControlIdx == idxVar);

                COLORREF rRangeBg = !pState->isFixedUnits ? RGB(26, 42, 62) : (isRangeHover ? RGB(40, 40, 44) : RGB(30, 30, 34));
                COLORREF rRangeBdr = !pState->isFixedUnits ? StudioTheme::AccentBlue : (isRangeHover ? RGB(85, 85, 90) : RGB(52, 52, 58));
                HBRUSH hbrRangePill = CreateSolidBrush(rRangeBg);
                HPEN hpenRangePill = CreatePen(PS_SOLID, 1, rRangeBdr);
                HGDIOBJ holdBrRP = SelectObject(hdcMem, hbrRangePill);
                HGDIOBJ holdPenRP = SelectObject(hdcMem, hpenRangePill);
                RoundRect(hdcMem, rcRangeRadio.left, rcRangeRadio.top, rcRangeRadio.right, rcRangeRadio.bottom, 6, 6);
                SelectObject(hdcMem, holdBrRP);
                SelectObject(hdcMem, holdPenRP);
                DeleteObject(hbrRangePill);
                DeleteObject(hpenRangePill);

                RECT rcCircRange = { rcRangeRadio.left + 8, rcRangeRadio.top + 6, rcRangeRadio.left + 22, rcRangeRadio.top + 20 };
                DrawCustomRadioButton(hdcMem, rcCircRange, !pState->isFixedUnits, isRangeHover);

                RECT rcLblRange = { rcRangeRadio.left + 26, rcRangeRadio.top, rcRangeRadio.right - 4, rcRangeRadio.bottom };
                SelectObject(hdcMem, !pState->isFixedUnits ? pState->hFontBold : pState->hFontSmall);
                SetTextColor(hdcMem, !pState->isFixedUnits ? RGB(255, 255, 255) : StudioTheme::TextSecondary);
                DrawTextW(hdcMem, L"Range", -1, &rcLblRange, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                totX += 94;

                if (pState->isFixedUnits)
                {
                    // Fixed Mode: Length: [-] [val] [+] Cars  •  (Exact fixed rake formation)
                    RECT rcTotFixLbl = { totX, totSetY, totX + 50, totSetY + 26 };
                    SelectObject(hdcMem, pState->hFontSmall);
                    SetTextColor(hdcMem, StudioTheme::TextSecondary);
                    DrawTextW(hdcMem, L"Length:", -1, &rcTotFixLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    totX += 50;

                    RECT rcTotFixDec = { totX, totSetY, totX + 24, totSetY + 26 };
                    ClickControl ccTotFixDec = { ClickControl::BTN_TOTAL_FIXED_DEC, rcTotFixDec };
                    int idxTotFixDec = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotFixDec);
                    DrawModernBtn(hdcMem, rcTotFixDec, L"-", pState->hoveredControlIdx == idxTotFixDec, pState->pressedControlIdx == idxTotFixDec, false, pState->hFontSmall);
                    totX += 26;

                    RECT rcTotFixVal = { totX, totSetY, totX + 44, totSetY + 26 };
                    ClickControl ccTotFixVal = { ClickControl::BTN_TOTAL_FIXED_EDIT, rcTotFixVal };
                    int idxTotFixVal = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotFixVal);
                    DrawModernBtn(hdcMem, rcTotFixVal, std::to_wstring(pState->activeConfig.minLength).c_str(), pState->hoveredControlIdx == idxTotFixVal, pState->pressedControlIdx == idxTotFixVal, false, pState->hFontBold);
                    totX += 46;

                    RECT rcTotFixInc = { totX, totSetY, totX + 24, totSetY + 26 };
                    ClickControl ccTotFixInc = { ClickControl::BTN_TOTAL_FIXED_INC, rcTotFixInc };
                    int idxTotFixInc = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotFixInc);
                    DrawModernBtn(hdcMem, rcTotFixInc, L"+", pState->hoveredControlIdx == idxTotFixInc, pState->pressedControlIdx == idxTotFixInc, false, pState->hFontSmall);
                    totX += 32;

                    RECT rcTotFixHint = { totX, totSetY, editorX + editorW - 14, totSetY + 26 };
                    SelectObject(hdcMem, pState->hFontSmall);
                    SetTextColor(hdcMem, StudioTheme::TextMuted);
                    std::wstring hint = L"Cars  •  Exact fixed " + std::to_wstring(pState->activeConfig.minLength) + L"-car rake formation";
                    DrawTextW(hdcMem, hint.c_str(), -1, &rcTotFixHint, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }
                else
                {
                    // Range Mode: Min: [-] [val] [+]   Max: [-] [val] [+] Cars  •  (Variable formation)
                    RECT rcTotMinLbl = { totX, totSetY, totX + 34, totSetY + 26 };
                    SelectObject(hdcMem, pState->hFontSmall);
                    SetTextColor(hdcMem, StudioTheme::TextSecondary);
                    DrawTextW(hdcMem, L"Min:", -1, &rcTotMinLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    totX += 34;

                    RECT rcTotMinDec = { totX, totSetY, totX + 24, totSetY + 26 };
                    ClickControl ccTotMinDec = { ClickControl::BTN_TOTAL_MIN_DEC, rcTotMinDec };
                    int idxTotMinDec = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotMinDec);
                    DrawModernBtn(hdcMem, rcTotMinDec, L"-", pState->hoveredControlIdx == idxTotMinDec, pState->pressedControlIdx == idxTotMinDec, false, pState->hFontSmall);
                    totX += 26;

                    RECT rcTotMinVal = { totX, totSetY, totX + 40, totSetY + 26 };
                    ClickControl ccTotMinVal = { ClickControl::BTN_TOTAL_MIN_EDIT, rcTotMinVal };
                    int idxTotMinVal = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotMinVal);
                    DrawModernBtn(hdcMem, rcTotMinVal, std::to_wstring(pState->activeConfig.minLength).c_str(), pState->hoveredControlIdx == idxTotMinVal, pState->pressedControlIdx == idxTotMinVal, false, pState->hFontBold);
                    totX += 42;

                    RECT rcTotMinInc = { totX, totSetY, totX + 24, totSetY + 26 };
                    ClickControl ccTotMinInc = { ClickControl::BTN_TOTAL_MIN_INC, rcTotMinInc };
                    int idxTotMinInc = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotMinInc);
                    DrawModernBtn(hdcMem, rcTotMinInc, L"+", pState->hoveredControlIdx == idxTotMinInc, pState->pressedControlIdx == idxTotMinInc, false, pState->hFontSmall);
                    totX += 36;

                    // Max: [-] [val] [+]
                    RECT rcTotMaxLbl = { totX, totSetY, totX + 34, totSetY + 26 };
                    DrawTextW(hdcMem, L"Max:", -1, &rcTotMaxLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    totX += 34;

                    RECT rcTotMaxDec = { totX, totSetY, totX + 24, totSetY + 26 };
                    ClickControl ccTotMaxDec = { ClickControl::BTN_TOTAL_MAX_DEC, rcTotMaxDec };
                    int idxTotMaxDec = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotMaxDec);
                    DrawModernBtn(hdcMem, rcTotMaxDec, L"-", pState->hoveredControlIdx == idxTotMaxDec, pState->pressedControlIdx == idxTotMaxDec, false, pState->hFontSmall);
                    totX += 26;

                    RECT rcTotMaxVal = { totX, totSetY, totX + 40, totSetY + 26 };
                    ClickControl ccTotMaxVal = { ClickControl::BTN_TOTAL_MAX_EDIT, rcTotMaxVal };
                    int idxTotMaxVal = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotMaxVal);
                    DrawModernBtn(hdcMem, rcTotMaxVal, std::to_wstring(pState->activeConfig.maxLength).c_str(), pState->hoveredControlIdx == idxTotMaxVal, pState->pressedControlIdx == idxTotMaxVal, false, pState->hFontBold);
                    totX += 42;

                    RECT rcTotMaxInc = { totX, totSetY, totX + 24, totSetY + 26 };
                    ClickControl ccTotMaxInc = { ClickControl::BTN_TOTAL_MAX_INC, rcTotMaxInc };
                    int idxTotMaxInc = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccTotMaxInc);
                    DrawModernBtn(hdcMem, rcTotMaxInc, L"+", pState->hoveredControlIdx == idxTotMaxInc, pState->pressedControlIdx == idxTotMaxInc, false, pState->hFontSmall);
                    totX += 36;

                    RECT rcTotVarHint = { totX, totSetY, editorX + editorW - 14, totSetY + 26 };
                    SelectObject(hdcMem, pState->hFontSmall);
                    SetTextColor(hdcMem, StudioTheme::TextMuted);
                    DrawTextW(hdcMem, L"Cars  •  Variable rake length", -1, &rcTotVarHint, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }

                edY += 56;

                // 6. Dedicated Scrollable Pools Container Card
                int poolsBoxH = (std::max)(360, h - edY - 12);
                RECT rcPoolsBox = { editorX, edY, editorX + editorW - 10, edY + poolsBoxH };
                pState->rcPoolsBoxLast = rcPoolsBox;
                {
                    HBRUSH hbrBox = CreateSolidBrush(RGB(22, 22, 26));
                    HPEN hPenBox = CreatePen(PS_SOLID, 1, StudioTheme::CardBorder);
                    HGDIOBJ holdBrB = SelectObject(hdcMem, hbrBox);
                    HGDIOBJ holdPenB = SelectObject(hdcMem, hPenBox);
                    RoundRect(hdcMem, rcPoolsBox.left, rcPoolsBox.top, rcPoolsBox.right, rcPoolsBox.bottom, 8, 8);
                    SelectObject(hdcMem, holdBrB);
                    SelectObject(hdcMem, holdPenB);
                    DeleteObject(hbrBox);
                    DeleteObject(hPenBox);
                }

                int poolsViewH = (std::max)(40, (int)(rcPoolsBox.bottom - rcPoolsBox.top - 12));
                RECT rcPoolsScroll = { rcPoolsBox.right - 10, rcPoolsBox.top + 4, rcPoolsBox.right - 2, rcPoolsBox.bottom - 4 };
                pState->m_editorScroll.SetBounds(rcPoolsScroll);
                pState->m_editorScroll.SetRange(0, (std::max)(0, pState->totalEditorH - 1), poolsViewH);
                pState->editorScrollY = pState->m_editorScroll.GetPos();

                HRGN hRgnPoolsClip = CreateRectRgn(rcPoolsBox.left + 2, rcPoolsBox.top + 4, rcPoolsBox.right - 12, rcPoolsBox.bottom - 4);
                SelectClipRgn(hdcMem, hRgnPoolsClip);

                int poolsStartY = rcPoolsBox.top + 8;
                edY = poolsStartY - pState->editorScrollY;
                int poolCardX = rcPoolsBox.left + 8;
                int poolCardW = (rcPoolsBox.right - 14) - poolCardX;

                // Pool Rule Cards (Full Pool-Card Parity)
                pState->bpPoolCardHits.clear();
                for (size_t p = 0; p < pState->activeConfig.pools.size(); ++p)
                {
                    const auto& pool = pState->activeConfig.pools[p];
                    bool isCollapsed = (pState->collapsedBlueprintPools.find((int)p) != pState->collapsedBlueprintPools.end());
                    int cardH = isCollapsed ? 34 : 76;
                    RECT rcPoolCard = { poolCardX, edY, poolCardX + poolCardW, edY + cardH };

                    bool isHoverPool = (pState->draggingBpPoolIdx == (int)p);
                    COLORREF cBg = isHoverPool ? RGB(32, 40, 52) : PoolTheme::CardBackground;
                    COLORREF cBorder = isHoverPool ? StudioTheme::AccentHover : PoolTheme::CardBorder;

                    HBRUSH hbrPC = CreateSolidBrush(cBg);
                    HPEN hPenPC = CreatePen(PS_SOLID, 1, cBorder);
                    HBRUSH holdBr1 = (HBRUSH)SelectObject(hdcMem, hbrPC);
                    HPEN holdPen1 = (HPEN)SelectObject(hdcMem, hPenPC);
                    RoundRect(hdcMem, rcPoolCard.left, rcPoolCard.top, rcPoolCard.right, rcPoolCard.bottom, 10, 10);
                    SelectObject(hdcMem, holdBr1);
                    SelectObject(hdcMem, holdPen1);
                    DeleteObject(hbrPC);
                    DeleteObject(hPenPC);

                    RECT rcCardHeader = { rcPoolCard.left, rcPoolCard.top, rcPoolCard.right, rcPoolCard.top + 34 };
                    StudioDlgState::BlueprintPoolCardHit bpch;
                    bpch.poolIdx = (int)p;
                    bpch.rcCard = rcPoolCard;
                    bpch.rcHeader = rcCardHeader;
                    pState->bpPoolCardHits.push_back(bpch);

                    // 1. Collapse Chevron Button
                    RECT rcChevronBtn = { rcPoolCard.left + 8, rcPoolCard.top + 5, rcPoolCard.left + 30, rcPoolCard.top + 29 };
                    ClickControl ccColToggle = { ClickControl::BTN_POOL_COLLAPSE_TOGGLE, rcChevronBtn, (int)p, -1 };
                    int idxCol = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccColToggle);
                    DrawModernBtn(hdcMem, rcChevronBtn, L"", pState->hoveredControlIdx == idxCol, pState->pressedControlIdx == idxCol, false, pState->hFontSmall, pState->hFontIconSmall, isCollapsed ? L"__TRI_DOWN__" : L"__TRI_UP__");

                    // 2. Pool Number & Name Text
                    std::wstring pNameText = L"#" + std::to_wstring(p + 1) + L"  " + pool.poolName;
                    SIZE szPName = { 0 };
                    SelectObject(hdcMem, pState->hFontBold);
                    GetTextExtentPoint32W(hdcMem, pNameText.c_str(), (int)pNameText.length(), &szPName);

                    int pNameLeft = rcPoolCard.left + 36;
                    int maxPNameW = rcPoolCard.right - 280 - pNameLeft - 110;
                    int pNameW = szPName.cx;
                    if (maxPNameW > 60 && pNameW > maxPNameW) pNameW = maxPNameW;

                    RECT rcPoolTitle = { pNameLeft, rcPoolCard.top, pNameLeft + pNameW, rcPoolCard.top + 34 };
                    SetTextColor(hdcMem, RGB(255, 255, 255));
                    DrawTextW(hdcMem, pNameText.c_str(), -1, &rcPoolTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

                    // 3. Interactive Role Badge Button (e.g. "• LeadLoco ▾")
                    int roleBadgeX = rcPoolTitle.right + 10;
                    std::wstring roleBadgeText = (pool.role.empty() ? L"Role: (None)" : pool.role) + L"  ▾";
                    SIZE szRole = { 0 };
                    SelectObject(hdcMem, pState->hFontSmall);
                    GetTextExtentPoint32W(hdcMem, roleBadgeText.c_str(), (int)roleBadgeText.length(), &szRole);
                    int roleBadgeW = szRole.cx + 20;
                    int roleBadgeMaxR = rcPoolCard.right - 280;
                    if (roleBadgeX + roleBadgeW > roleBadgeMaxR) {
                        roleBadgeW = roleBadgeMaxR - roleBadgeX;
                    }

                    if (roleBadgeW >= 40)
                    {
                        RECT rcRoleBadge = { roleBadgeX, rcPoolCard.top + 5, roleBadgeX + roleBadgeW, rcPoolCard.top + 29 };
                        ClickControl ccRole = { ClickControl::BTN_POOL_ROLE_PICK, rcRoleBadge, (int)p, -1 };
                        int idxRole = (int)pState->clickControls.size();
                        pState->clickControls.push_back(ccRole);
                        DrawModernBtn(hdcMem, rcRoleBadge, roleBadgeText.c_str(), pState->hoveredControlIdx == idxRole, pState->pressedControlIdx == idxRole, false, pState->hFontSmall);
                    }

                    // 4. Header Action Buttons: [Rename], [Clone], [▲ Up], [▼ Down], [🗑️ Delete]
                    int hBtnR = rcPoolCard.right - 8;
                    int hBtnY = rcPoolCard.top + 5;
                    int hBtnH = 24;

                    // [Delete]
                    hBtnR -= 30;
                    RECT rcBtnPDel = { hBtnR, hBtnY, hBtnR + 28, hBtnY + hBtnH };
                    ClickControl ccPDel = { ClickControl::BTN_POOL_DELETE, rcBtnPDel, (int)p, -1 };
                    int idxPDel = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccPDel);
                    DrawModernBtn(hdcMem, rcBtnPDel, L"", pState->hoveredControlIdx == idxPDel, pState->pressedControlIdx == idxPDel, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE74D");

                    // [▼ Down]
                    hBtnR -= 26;
                    RECT rcBtnPDn = { hBtnR, hBtnY, hBtnR + 24, hBtnY + hBtnH };
                    ClickControl ccPDn = { ClickControl::BTN_POOL_DOWN, rcBtnPDn, (int)p, -1 };
                    int idxPDn = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccPDn);
                    DrawModernBtn(hdcMem, rcBtnPDn, L"", pState->hoveredControlIdx == idxPDn, pState->pressedControlIdx == idxPDn, false, pState->hFontSmall, pState->hFontIconSmall, L"__TRI_DOWN__");

                    // [▲ Up]
                    hBtnR -= 26;
                    RECT rcBtnPUp = { hBtnR, hBtnY, hBtnR + 24, hBtnY + hBtnH };
                    ClickControl ccPUp = { ClickControl::BTN_POOL_UP, rcBtnPUp, (int)p, -1 };
                    int idxPUp = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccPUp);
                    DrawModernBtn(hdcMem, rcBtnPUp, L"", pState->hoveredControlIdx == idxPUp, pState->pressedControlIdx == idxPUp, false, pState->hFontSmall, pState->hFontIconSmall, L"__TRI_UP__");

                    // [Clone]
                    hBtnR -= 70;
                    RECT rcBtnPClone = { hBtnR, hBtnY, hBtnR + 66, hBtnY + hBtnH };
                    ClickControl ccPClone = { ClickControl::BTN_POOL_CLONE, rcBtnPClone, (int)p, -1 };
                    int idxPClone = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccPClone);
                    DrawModernBtn(hdcMem, rcBtnPClone, L"Clone", pState->hoveredControlIdx == idxPClone, pState->pressedControlIdx == idxPClone, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE8C8");

                    // [Rename]
                    hBtnR -= 78;
                    RECT rcBtnPRename = { hBtnR, hBtnY, hBtnR + 74, hBtnY + hBtnH };
                    ClickControl ccPRename = { ClickControl::BTN_POOL_RENAME, rcBtnPRename, (int)p, -1 };
                    int idxPRename = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccPRename);
                    DrawModernBtn(hdcMem, rcBtnPRename, L"Rename", pState->hoveredControlIdx == idxPRename, pState->pressedControlIdx == idxPRename, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE70F");

                    if (!isCollapsed)
                    {
                        // Settings row (Y = rcPoolCard.top + 38)
                        int setY = rcPoolCard.top + 38;
                        int curX = rcPoolCard.left + 16;

                        // Min Count: [-] [val] [+]
                        SelectObject(hdcMem, pState->hFontSmall);
                        SetTextColor(hdcMem, StudioTheme::TextSecondary);
                        RECT rcMinLbl = { curX, setY, curX + 32, setY + 26 };
                        DrawTextW(hdcMem, L"Min:", -1, &rcMinLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                        curX += 32;

                        RECT rcMinDec = { curX, setY, curX + 24, setY + 26 };
                        ClickControl ccMinDec = { ClickControl::BTN_POOL_MIN_DEC, rcMinDec, (int)p, -1 };
                        int idxMinDec = (int)pState->clickControls.size();
                        pState->clickControls.push_back(ccMinDec);
                        DrawModernBtn(hdcMem, rcMinDec, L"-", pState->hoveredControlIdx == idxMinDec, pState->pressedControlIdx == idxMinDec, false, pState->hFontSmall);
                        curX += 26;

                        RECT rcMinVal = { curX, setY, curX + 36, setY + 26 };
                        ClickControl ccMinVal = { ClickControl::BTN_POOL_MIN_EDIT, rcMinVal, (int)p, -1 };
                        int idxMinVal = (int)pState->clickControls.size();
                        pState->clickControls.push_back(ccMinVal);
                        DrawModernBtn(hdcMem, rcMinVal, std::to_wstring(pool.minCount).c_str(), pState->hoveredControlIdx == idxMinVal, pState->pressedControlIdx == idxMinVal, false, pState->hFontBold);
                        curX += 38;

                        RECT rcMinInc = { curX, setY, curX + 24, setY + 26 };
                        ClickControl ccMinInc = { ClickControl::BTN_POOL_MIN_INC, rcMinInc, (int)p, -1 };
                        int idxMinInc = (int)pState->clickControls.size();
                        pState->clickControls.push_back(ccMinInc);
                        DrawModernBtn(hdcMem, rcMinInc, L"+", pState->hoveredControlIdx == idxMinInc, pState->pressedControlIdx == idxMinInc, false, pState->hFontSmall);
                        curX += 34;

                        // Max Count: [-] [val] [+]
                        RECT rcMaxLbl = { curX, setY, curX + 34, setY + 26 };
                        DrawTextW(hdcMem, L"Max:", -1, &rcMaxLbl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                        curX += 34;

                        RECT rcMaxDec = { curX, setY, curX + 24, setY + 26 };
                        ClickControl ccMaxDec = { ClickControl::BTN_POOL_MAX_DEC, rcMaxDec, (int)p, -1 };
                        int idxMaxDec = (int)pState->clickControls.size();
                        pState->clickControls.push_back(ccMaxDec);
                        DrawModernBtn(hdcMem, rcMaxDec, L"-", pState->hoveredControlIdx == idxMaxDec, pState->pressedControlIdx == idxMaxDec, false, pState->hFontSmall);
                        curX += 26;

                        RECT rcMaxVal = { curX, setY, curX + 36, setY + 26 };
                        ClickControl ccMaxVal = { ClickControl::BTN_POOL_MAX_EDIT, rcMaxVal, (int)p, -1 };
                        int idxMaxVal = (int)pState->clickControls.size();
                        pState->clickControls.push_back(ccMaxVal);
                        DrawModernBtn(hdcMem, rcMaxVal, std::to_wstring(pool.maxCount).c_str(), pState->hoveredControlIdx == idxMaxVal, pState->pressedControlIdx == idxMaxVal, false, pState->hFontBold);
                        curX += 38;

                        RECT rcMaxInc = { curX, setY, curX + 24, setY + 26 };
                        ClickControl ccMaxInc = { ClickControl::BTN_POOL_MAX_INC, rcMaxInc, (int)p, -1 };
                        int idxMaxInc = (int)pState->clickControls.size();
                        pState->clickControls.push_back(ccMaxInc);
                        DrawModernBtn(hdcMem, rcMaxInc, L"+", pState->hoveredControlIdx == idxMaxInc, pState->pressedControlIdx == idxMaxInc, false, pState->hFontSmall);
                        curX += 38;

                        // Filter Tags Button + Clear Tags Button
                        int clearBtnW = pool.filterTag.empty() ? 0 : 28;
                        int tagsRight = (rcPoolCard.right - 14) - (clearBtnW > 0 ? clearBtnW + 4 : 0);
                        int tagsW = tagsRight - curX;
                        if (tagsW > 60)
                        {
                            RECT rcTagsBtn = { curX, setY, tagsRight, setY + 26 };
                            ClickControl ccTags = { ClickControl::BTN_POOL_EDIT, rcTagsBtn, (int)p, -1 };
                            int idxTags = (int)pState->clickControls.size();
                            pState->clickControls.push_back(ccTags);
                            std::wstring tText = pool.filterTag.empty() ? L"Tags: (None)" : (L"Tags: " + pool.filterTag);
                            DrawModernBtn(hdcMem, rcTagsBtn, tText.c_str(), pState->hoveredControlIdx == idxTags, pState->pressedControlIdx == idxTags, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE8EC");

                            if (!pool.filterTag.empty())
                            {
                                RECT rcClearTags = { tagsRight + 4, setY, rcPoolCard.right - 14, setY + 26 };
                                ClickControl ccClear = { ClickControl::BTN_POOL_CLEAR_TAGS, rcClearTags, (int)p, -1 };
                                int idxClear = (int)pState->clickControls.size();
                                pState->clickControls.push_back(ccClear);
                                DrawModernBtn(hdcMem, rcClearTags, L"\x2715", pState->hoveredControlIdx == idxClear, pState->pressedControlIdx == idxClear, false, pState->hFontSmall);
                            }
                        }
                    }

                    edY += cardH + 10;
                }

                if (pState->isBpPoolDragging)
                {
                    DrawSolidYellowDropIndicator(hdcMem, pState->rcBpPoolDropIndicator);
                }

                // Bottom Actions: [💾 Save .train Blueprint], [➡️ Switch to Bindings Tab]
                edY += 12;
                pState->totalEditorH = (edY + pState->editorScrollY) - poolsStartY + 12;

                SelectClipRgn(hdcMem, hRgnEditorClip);
                DeleteObject(hRgnPoolsClip);

                pState->totalPageH = (rcPoolsBox.bottom + 12 + pState->pageScrollY) - topY;
            }

            SelectClipRgn(hdcMem, NULL);
            DeleteObject(hRgnEditorClip);
            pState->m_editorScroll.Paint(hdcMem, CLR_INVALID, PoolTheme::GutterBackground);
            pState->m_pageScroll.Paint(hdcMem, CLR_INVALID, PoolTheme::GutterBackground);
        }
        else
        {
            // =========================================================================
            // TAB 1: ROLLING STOCK BINDINGS (.bindings)
            // =========================================================================
            pState->ShowEditorFields(false);

            pState->ShowEditorFields(false);

            int bndX = editorX;
            int bndW = editorW;
            int bndY = topY + 16;

            RECT rcBindingsClip = { bndX - 4, topY, w, h };
            HRGN hRgnBindingsClip = CreateRectRgn(rcBindingsClip.left, rcBindingsClip.top, rcBindingsClip.right, rcBindingsClip.bottom);
            SelectClipRgn(hdcMem, hRgnBindingsClip);

            if (pState->selectedConfigIdx < 0 || pState->activeConfig.id.empty())
            {
                SelectObject(hdcMem, pState->hFontIcon);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcIconPlace = { bndX, topY + 130, bndX + bndW, topY + 170 };
                DrawTextW(hdcMem, L"\xE8EC", -1, &rcIconPlace, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                SelectObject(hdcMem, pState->hFontTitle);
                SetTextColor(hdcMem, StudioTheme::TextSecondary);
                RECT rcTitlePlace = { bndX, topY + 175, bndX + bndW, topY + 205 };
                DrawTextW(hdcMem, L"No Train Blueprint Selected", -1, &rcTitlePlace, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

                SelectObject(hdcMem, pState->hFontSmall);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcDescPlace = { bndX + 40, topY + 210, bndX + bndW - 40, topY + 270 };
                DrawTextW(hdcMem, L"Select a train blueprint from the left panel to configure its rolling stock bindings.", -1, &rcDescPlace, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
            }
            else
            {
                // Top Blueprint Header Card
                RECT rcTopCard = { bndX, bndY, bndX + bndW, bndY + 84 };
                HBRUSH hbrTop = CreateSolidBrush(StudioTheme::CardBg);
                HPEN hPenTop = CreatePen(PS_SOLID, 1, StudioTheme::CardBorder);
                SelectObject(hdcMem, hbrTop);
                SelectObject(hdcMem, hPenTop);
                RoundRect(hdcMem, rcTopCard.left, rcTopCard.top, rcTopCard.right, rcTopCard.bottom, 8, 8);
                DeleteObject(hbrTop);
                DeleteObject(hPenTop);

                SelectObject(hdcMem, pState->hFontBold);
                SetTextColor(hdcMem, RGB(255, 255, 255));
                RECT rcTopTitle = { bndX + 16, bndY + 10, bndX + bndW - 350, bndY + 30 };
                DrawTextW(hdcMem, (pState->activeConfig.name.empty() ? L"No Blueprint Selected" : pState->activeConfig.name).c_str(), -1, &rcTopTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                SelectObject(hdcMem, pState->hFontSmall);
                SetTextColor(hdcMem, StudioTheme::TextSecondary);
                std::wstring topSub = L"Blueprint ID: " + pState->activeConfig.id + L"  •  Category: " + pState->activeConfig.category + L"  •  Type: " + pState->activeConfig.trainType;
                RECT rcTopSub = { bndX + 16, bndY + 32, bndX + bndW - 350, bndY + 50 };
                DrawTextW(hdcMem, topSub.c_str(), -1, &rcTopSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                std::wstring bindPath = TrainConfigManager::GetBindingFilePathForConfig(pState->activeConfig);
                SetTextColor(hdcMem, StudioTheme::TextMuted);
                RECT rcTopPath = { bndX + 16, bndY + 50, bndX + bndW - 350, bndY + 68 };
                DrawTextW(hdcMem, (L"Binding File: " + bindPath).c_str(), -1, &rcTopPath, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);

                // Top Buttons Row 1: [✨ Smart Match], [💾 Save Bindings], [📂 Open Folder]
                int tbX = bndX + bndW - 340;
                int tbBtnY = bndY + 10;

                RECT rcSmart = { tbX, tbBtnY, tbX + 130, tbBtnY + 32 };
                ClickControl ccSmart = { ClickControl::BTN_BIND_SMART_MATCH, rcSmart };
                int idxSmart = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccSmart);
                DrawModernBtn(hdcMem, rcSmart, L"Smart Match", pState->hoveredControlIdx == idxSmart, pState->pressedControlIdx == idxSmart, false, pState->hFontBold, pState->hFontIconSmall, L"\xE706");

                // Top Buttons Row 2: Compact anti-aliased GDI+ pill toggle switch centered under Row 1 buttons (320px total width)
                int muW = 136;
                int muX = tbX + (320 - muW) / 2;
                RECT rcMatchUntagged = { muX, tbBtnY + 40, muX + muW, tbBtnY + 62 };
                ClickControl ccMU = { ClickControl::BTN_BIND_TOGGLE_MATCH_UNTAGGED, rcMatchUntagged };
                int idxMU = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccMU);
                {
                    bool isOn = pState->matchUntaggedByName;
                    bool isHov = (pState->hoveredControlIdx == idxMU);
                    float t = pState->matchUntaggedAnim;
                    if (t < 0.0f) t = 0.0f;
                    if (t > 1.0f) t = 1.0f;

                    int trackW = 34, trackH = 18;
                    int trackY = rcMatchUntagged.top + (22 - trackH) / 2;
                    RECT rcTrack = { rcMatchUntagged.left, trackY, rcMatchUntagged.left + trackW, trackY + trackH };

                    Gdiplus::Graphics gfx(hdcMem);
                    gfx.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

                    auto lerpByte = [](int a, int b, float f) -> BYTE {
                        return (BYTE)(a + (b - a) * f + 0.5f);
                    };

                    int offR = isHov ? 58 : 44, offG = isHov ? 62 : 47, offB = isHov ? 72 : 56;
                    int onR  = isHov ? 40 : 0,  onG  = isHov ? 155 : 122, onB  = isHov ? 255 : 204;
                    Gdiplus::Color gpTrackFill(255, lerpByte(offR, onR, t), lerpByte(offG, onG, t), lerpByte(offB, onB, t));
                    Gdiplus::Color gpTrackBorder(255, lerpByte(80, onR, t), lerpByte(84, onG, t), lerpByte(98, onB, t));

                    Gdiplus::GraphicsPath pillPath;
                    pillPath.AddArc((Gdiplus::REAL)rcTrack.left, (Gdiplus::REAL)rcTrack.top, (Gdiplus::REAL)trackH, (Gdiplus::REAL)trackH, 90.0f, 180.0f);
                    pillPath.AddArc((Gdiplus::REAL)(rcTrack.right - trackH), (Gdiplus::REAL)rcTrack.top, (Gdiplus::REAL)trackH, (Gdiplus::REAL)trackH, 270.0f, 180.0f);
                    pillPath.CloseFigure();

                    Gdiplus::SolidBrush brTrack(gpTrackFill);
                    Gdiplus::Pen penTrack(gpTrackBorder, 1.0f);
                    gfx.FillPath(&brTrack, &pillPath);
                    gfx.DrawPath(&penTrack, &pillPath);

                    int thumbD = 12;
                    Gdiplus::REAL thumbStart = (Gdiplus::REAL)(rcTrack.left + 3);
                    Gdiplus::REAL thumbEnd   = (Gdiplus::REAL)(rcTrack.right - thumbD - 3);
                    Gdiplus::REAL thumbX = thumbStart + t * (thumbEnd - thumbStart);
                    Gdiplus::REAL thumbY = (Gdiplus::REAL)(rcTrack.top + (trackH - thumbD) / 2.0f);
                    int thOffR = isHov ? 220 : 180, thOffG = isHov ? 224 : 185, thOffB = isHov ? 232 : 196;
                    Gdiplus::Color gpThumb(255, lerpByte(thOffR, 255, t), lerpByte(thOffG, 255, t), lerpByte(thOffB, 255, t));
                    Gdiplus::SolidBrush brThumb(gpThumb);
                    gfx.FillEllipse(&brThumb, thumbX, thumbY, (Gdiplus::REAL)thumbD, (Gdiplus::REAL)thumbD);

                    RECT rcMuTxt = { rcTrack.right + 8, rcMatchUntagged.top, rcMatchUntagged.right, rcMatchUntagged.bottom };
                    SelectObject(hdcMem, pState->hFontSmall);
                    SetTextColor(hdcMem, isOn || isHov ? StudioTheme::TextPrimary : StudioTheme::TextSecondary);
                    DrawTextW(hdcMem, L"Match Untagged", -1, &rcMuTxt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }

                tbX += 136;

                RECT rcSaveB = { tbX, tbBtnY, tbX + 140, tbBtnY + 32 };
                ClickControl ccSaveB = { ClickControl::BTN_BIND_SAVE, rcSaveB };
                int idxSaveB = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccSaveB);
                DrawModernBtn(hdcMem, rcSaveB, L"Save Bindings", pState->hoveredControlIdx == idxSaveB, pState->pressedControlIdx == idxSaveB, true, pState->hFontBold, pState->hFontIcon, L"\xE74E");
                tbX += 146;

                RECT rcOpenB = { tbX, tbBtnY, tbX + 38, tbBtnY + 32 };
                ClickControl ccOpenB = { ClickControl::BTN_BIND_OPEN_FOLDER, rcOpenB };
                int idxOpenB = (int)pState->clickControls.size();
                pState->clickControls.push_back(ccOpenB);
                DrawModernBtn(hdcMem, rcOpenB, L"", pState->hoveredControlIdx == idxOpenB, pState->pressedControlIdx == idxOpenB, false, pState->hFontBold, pState->hFontIconSmall, L"\xE838");

                bndY += 98;

                // Dedicated Scrollable Pool Bindings Container Card
                RECT rcBindingsBox = { bndX, bndY, bndX + bndW, (std::max)(bndY + 140, h - 12) };
                {
                    HBRUSH hbrBBox = CreateSolidBrush(RGB(22, 22, 26));
                    HPEN hPenBBox = CreatePen(PS_SOLID, 1, StudioTheme::CardBorder);
                    HGDIOBJ holdBrB = SelectObject(hdcMem, hbrBBox);
                    HGDIOBJ holdPenB = SelectObject(hdcMem, hPenBBox);
                    RoundRect(hdcMem, rcBindingsBox.left, rcBindingsBox.top, rcBindingsBox.right, rcBindingsBox.bottom, 8, 8);
                    SelectObject(hdcMem, holdBrB);
                    SelectObject(hdcMem, holdPenB);
                    DeleteObject(hbrBBox);
                    DeleteObject(hPenBBox);
                }

                int bindingsViewH = (std::max)(40, (int)(rcBindingsBox.bottom - rcBindingsBox.top - 12));
                RECT rcBindingsScroll = { rcBindingsBox.right - 10, rcBindingsBox.top + 4, rcBindingsBox.right - 2, rcBindingsBox.bottom - 4 };
                pState->m_bindingsScroll.SetBounds(rcBindingsScroll);
                pState->m_bindingsScroll.SetRange(0, (std::max)(0, pState->totalBindingsH - 1), bindingsViewH);
                pState->bindingsScrollY = pState->m_bindingsScroll.GetPos();

                HRGN hRgnBindingsBoxClip = CreateRectRgn(rcBindingsBox.left + 2, rcBindingsBox.top + 4, rcBindingsBox.right - 12, rcBindingsBox.bottom - 4);
                SelectClipRgn(hdcMem, hRgnBindingsBoxClip);

                int bindingsStartY = rcBindingsBox.top + 8;
                bndY = bindingsStartY - pState->bindingsScrollY;
                int bndCardX = rcBindingsBox.left + 8;
                int bndCardW = (rcBindingsBox.right - 14) - bndCardX;

                // Pool Stock Allotment Cards
                pState->bindingPoolCardHits.clear();
                pState->bindingUnitChipHits.clear();
                pState->bindingUnitsBoxHits.clear();

                for (size_t p = 0; p < pState->activeConfig.pools.size(); ++p)
                {
                    const auto& pool = pState->activeConfig.pools[p];
                    TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                    int unitCount = pBP ? (int)pBP->units.size() : 0;
                    bool isCollapsed = pState->collapsedBindingPools.count((int)p) > 0;

                    int chipH = 24;
                    int unitsAreaH = (unitCount == 0) ? 42 : (28 + ((unitCount + 1) / 2) * (chipH + 4) + 10);
                    int cardH = isCollapsed ? 34 : (62 + unitsAreaH + 10);

                    RECT rcCard = { bndCardX, bndY, bndCardX + bndCardW, bndY + cardH };

                    bool isHoverPool = (pState->dragHoverPoolIdx == (int)p) || (pState->isUnitDragging && pState->unitDropTargetPool == (int)p);
                    COLORREF bg = isHoverPool ? RGB(32, 40, 52) : StudioTheme::CardBg;
                    COLORREF bdr = isHoverPool ? RGB(0, 160, 255) : StudioTheme::CardBorder;

                    HBRUSH hbr = CreateSolidBrush(bg);
                    HPEN hPen = CreatePen(PS_SOLID, isHoverPool ? 2 : 1, bdr);
                    SelectObject(hdcMem, hbr);
                    SelectObject(hdcMem, hPen);
                    RoundRect(hdcMem, rcCard.left, rcCard.top, rcCard.right, rcCard.bottom, 8, 8);
                    DeleteObject(hbr);
                    DeleteObject(hPen);

                    // Register BindingPoolCardHit
                    StudioDlgState::BindingPoolCardHit bch;
                    bch.poolIdx = (int)p;
                    bch.rcCard = rcCard;
                    bch.rcHeader = { rcCard.left, rcCard.top, rcCard.right, rcCard.top + 34 };
                    pState->bindingPoolCardHits.push_back(bch);

                    // 1. Collapse Chevron Button
                    RECT rcChevronBtn = { rcCard.left + 8, rcCard.top + 5, rcCard.left + 30, rcCard.top + 29 };
                    ClickControl ccColToggle = { ClickControl::BTN_BIND_POOL_COLLAPSE_TOGGLE, rcChevronBtn, (int)p, -1 };
                    int idxCol = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccColToggle);
                    DrawModernBtn(hdcMem, rcChevronBtn, L"", pState->hoveredControlIdx == idxCol, pState->pressedControlIdx == idxCol, false, pState->hFontSmall, pState->hFontIconSmall, isCollapsed ? L"__TRI_DOWN__" : L"__TRI_UP__");

                    // 2. Pool Number Badge & Name: e.g. "#1  DTC-FRONT"
                    std::wstring pNameText = L"#" + std::to_wstring(p + 1) + L"  " + pool.poolName;
                    SIZE szPName = { 0 };
                    SelectObject(hdcMem, pState->hFontBold);
                    GetTextExtentPoint32W(hdcMem, pNameText.c_str(), (int)pNameText.length(), &szPName);

                    int pNameLeft = rcCard.left + 36;
                    int maxPNameW = rcCard.right - 580 - pNameLeft;
                    int pNameW = szPName.cx;
                    if (maxPNameW > 60 && pNameW > maxPNameW) pNameW = maxPNameW;

                    RECT rcPName = { pNameLeft, rcCard.top, pNameLeft + pNameW, rcCard.top + 34 };
                    SetTextColor(hdcMem, RGB(255, 255, 255));
                    DrawTextW(hdcMem, pNameText.c_str(), -1, &rcPName, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

                    // 3. Header Action Buttons on Right: [Flip Policy], [Mode], [Copy], [Paste], [Clear All], Unit Count text
                    int hBtnR = rcCard.right - 8;
                    int hBtnY = rcCard.top + 5;
                    int hBtnH = 24;

                    // [Clear All]
                    hBtnR -= 74;
                    RECT rcClearBtn = { hBtnR, hBtnY, hBtnR + 70, hBtnY + hBtnH };
                    ClickControl ccClear = { ClickControl::BTN_BIND_POOL_CLEAR_UNITS, rcClearBtn, (int)p, -1 };
                    int idxClear = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccClear);
                    DrawModernBtn(hdcMem, rcClearBtn, L"Clear", pState->hoveredControlIdx == idxClear, pState->pressedControlIdx == idxClear, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE74D");

                    // [Paste]
                    hBtnR -= 70;
                    RECT rcPasteBtn = { hBtnR, hBtnY, hBtnR + 66, hBtnY + hBtnH };
                    ClickControl ccPaste = { ClickControl::BTN_BIND_POOL_PASTE_UNITS, rcPasteBtn, (int)p, -1 };
                    int idxPaste = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccPaste);
                    DrawModernBtn(hdcMem, rcPasteBtn, L"Paste", pState->hoveredControlIdx == idxPaste, pState->pressedControlIdx == idxPaste, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE77F");

                    // [Copy]
                    hBtnR -= 68;
                    RECT rcCopyBtn = { hBtnR, hBtnY, hBtnR + 64, hBtnY + hBtnH };
                    ClickControl ccCopy = { ClickControl::BTN_BIND_POOL_COPY_UNITS, rcCopyBtn, (int)p, -1 };
                    int idxCopy = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccCopy);
                    DrawModernBtn(hdcMem, rcCopyBtn, L"Copy", pState->hoveredControlIdx == idxCopy, pState->pressedControlIdx == idxCopy, false, pState->hFontSmall, pState->hFontIconSmall, L"\xE8C8");

                    // [Pick Mode]
                    hBtnR -= 114;
                    RECT rcBndMode = { hBtnR, hBtnY, hBtnR + 110, hBtnY + hBtnH };
                    ClickControl ccBndMode = { ClickControl::BTN_BIND_POOL_MODE_TOGGLE, rcBndMode, (int)p, -1 };
                    int idxBndMode = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccBndMode);
                    PoolManager::PoolPickMode pMode = pBP ? pBP->pickMode : PoolManager::PoolPickMode::Random;
                    const wchar_t* bndModeStr = (pMode == PoolManager::PoolPickMode::Random) ? L"Mode: Random" : L"Mode: Order";
                    const wchar_t* bndModeIcon = (pMode == PoolManager::PoolPickMode::Random) ? L"\xE8B9" : L"\xE8D7";
                    DrawModernBtn(hdcMem, rcBndMode, bndModeStr, pState->hoveredControlIdx == idxBndMode, pState->pressedControlIdx == idxBndMode, false, pState->hFontSmall, pState->hFontIconSmall, bndModeIcon);

                    // [Flip Policy]
                    hBtnR -= 120;
                    RECT rcBndFlip = { hBtnR, hBtnY, hBtnR + 116, hBtnY + hBtnH };
                    ClickControl ccBndFlip = { ClickControl::BTN_BIND_POOL_FLIP_TOGGLE, rcBndFlip, (int)p, -1 };
                    int idxBndFlip = (int)pState->clickControls.size();
                    pState->clickControls.push_back(ccBndFlip);
                    PoolManager::PoolFlipPolicy pPolicy = pBP ? pBP->flipPolicy : PoolManager::PoolFlipPolicy::ForwardOnly;
                    const wchar_t* flipText = L"Flip: Forward";
                    const wchar_t* flipIcon = L"\xE72B";
                    if (pPolicy == PoolManager::PoolFlipPolicy::AllowRandom) {
                        flipText = L"Flip: Random";
                        flipIcon = L"\xE745";
                    }
                    else if (pPolicy == PoolManager::PoolFlipPolicy::AlwaysFlipped) {
                        flipText = L"Flip: Reversed";
                        flipIcon = L"\xE72A";
                    }
                    DrawModernBtn(hdcMem, rcBndFlip, flipText, pState->hoveredControlIdx == idxBndFlip, pState->pressedControlIdx == idxBndFlip, false, pState->hFontSmall, pState->hFontIconSmall, flipIcon);

                    // Unit Count & Missing badge
                    int missingCount = 0;
                    if (pBP)
                    {
                        for (const auto& u : pBP->units)
                        {
                            if (u.szFolder.empty()) missingCount++;
                        }
                    }

                    SelectObject(hdcMem, pState->hFontSmall);
                    if (missingCount > 0)
                    {
                        SetTextColor(hdcMem, RGB(255, 110, 110));
                        std::wstring cntStr = std::to_wstring(unitCount) + L" allocated (" + std::to_wstring(missingCount) + L" missing \x26A0)";
                        RECT rcCount = { hBtnR - 200, rcCard.top, hBtnR - 6, rcCard.top + 34 };
                        DrawTextW(hdcMem, cntStr.c_str(), -1, &rcCount, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                    }
                    else
                    {
                        SetTextColor(hdcMem, StudioTheme::TextMuted);
                        RECT rcCount = { hBtnR - 92, rcCard.top, hBtnR - 6, rcCard.top + 34 };
                        std::wstring cntStr = std::to_wstring(unitCount) + L" allocated";
                        DrawTextW(hdcMem, cntStr.c_str(), -1, &rcCount, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                    }

                    // Role Subtitle on Header Row
                    int roleLeft = rcPName.right + 12;
                    SetTextColor(hdcMem, RGB(96, 205, 255));
                    RECT rcRole = { roleLeft, rcCard.top, hBtnR - 78, rcCard.top + 34 };
                    std::wstring rTextP = L"Role: " + pool.role;
                    DrawTextW(hdcMem, rTextP.c_str(), -1, &rcRole, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

                    if (!isCollapsed)
                    {
                        // Dedicated Tags Row below Header
                        SelectObject(hdcMem, pState->hFontSmall);
                        SetTextColor(hdcMem, StudioTheme::TextSecondary);
                        RECT rcTags = { rcCard.left + 16, rcCard.top + 36, rcCard.right - 16, rcCard.top + 54 };
                        std::wstring tagsText = L"Tags: " + (pool.filterTag.empty() ? L"(None)" : pool.filterTag);
                        DrawTextW(hdcMem, tagsText.c_str(), -1, &rcTags, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

                        // Units Box Area (matching PoolManagerDlg style)
                        int boxY = rcCard.top + 56;
                        RECT rcUnitsBox = { rcCard.left + 14, boxY, rcCard.right - 14, boxY + unitsAreaH };

                        HBRUSH hbrUBox = CreateSolidBrush(PoolTheme::UnitsBoxBackground);
                        HPEN hpenUBox = CreatePen(PS_SOLID, 1, PoolTheme::UnitsBoxBorder);
                        SelectObject(hdcMem, hbrUBox);
                        SelectObject(hdcMem, hpenUBox);
                        RoundRect(hdcMem, rcUnitsBox.left, rcUnitsBox.top, rcUnitsBox.right, rcUnitsBox.bottom, 6, 6);
                        DeleteObject(hbrUBox);
                        DeleteObject(hpenUBox);

                        StudioDlgState::BindingUnitsBoxHit ubh;
                        ubh.poolIdx = (int)p;
                        ubh.rcUnitsBox = rcUnitsBox;
                        pState->bindingUnitsBoxHits.push_back(ubh);

                        if (unitCount == 0)
                        {
                            SelectObject(hdcMem, pState->hFontSmall);
                            SetTextColor(hdcMem, PoolTheme::TextMuted);
                            DrawTextW(hdcMem, L"Drag and drop rolling stock units here from Stock Library or click Smart Match above", -1, &rcUnitsBox, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                        }
                        else
                        {
                            int colTotalW = (rcUnitsBox.right - rcUnitsBox.left - 24) / 2;
                            int numW = 20;
                            for (int u = 0; u < unitCount; ++u)
                            {
                                const auto& unit = pBP->units[u];
                                int col = u % 2;
                                int row = u / 2;
                                int colX = rcUnitsBox.left + 8 + col * (colTotalW + 8);
                                int chipY = rcUnitsBox.top + 8 + row * (chipH + 4);

                                // Number label outside card towards left
                                RECT rcNum = { colX, chipY, colX + numW - 4, chipY + chipH };
                                SelectObject(hdcMem, pState->hFontBadge ? pState->hFontBadge : pState->hFontSmall);
                                SetTextColor(hdcMem, RGB(255, 255, 255));
                                std::wstring numStr = std::to_wstring(u + 1) + L".";
                                DrawTextW(hdcMem, numStr.c_str(), -1, &rcNum, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                                int chipX = colX + numW;
                                int chipW = colTotalW - numW;
                                RECT rcChip = { chipX, chipY, chipX + chipW, chipY + chipH };

                                StudioDlgState::BindingUnitChipHit uch;
                                uch.poolIdx = (int)p;
                                uch.unitIdx = u;
                                uch.rcChip = { colX, chipY, chipX + chipW, chipY + chipH };
                                pState->bindingUnitChipHits.push_back(uch);

                                bool isMissing = unit.szFolder.empty();
                                COLORREF chipBg = isMissing ? RGB(55, 20, 20) : PoolTheme::ChipBackground;
                                COLORREF chipBdr = isMissing ? RGB(200, 50, 50) : PoolTheme::ChipBorder;

                                HBRUSH hbrChip = CreateSolidBrush(chipBg);
                                HPEN hpenChip = CreatePen(PS_SOLID, 1, chipBdr);
                                SelectObject(hdcMem, hbrChip);
                                SelectObject(hdcMem, hpenChip);
                                RoundRect(hdcMem, rcChip.left, rcChip.top, rcChip.right, rcChip.bottom, 4, 4);
                                DeleteObject(hbrChip);
                                DeleteObject(hpenChip);

                                // Unit Icon
                                SelectObject(hdcMem, pState->hFontIconSmall);
                                if (isMissing)
                                {
                                    SetTextColor(hdcMem, RGB(255, 90, 90));
                                    RECT rcUIcon = { rcChip.left + 6, rcChip.top, rcChip.left + 22, rcChip.bottom };
                                    DrawTextW(hdcMem, L"\xE7BA", -1, &rcUIcon, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                                }
                                else
                                {
                                    SetTextColor(hdcMem, unit.isEngine ? RGB(96, 205, 255) : RGB(220, 180, 100));
                                    RECT rcUIcon = { rcChip.left + 6, rcChip.top, rcChip.left + 22, rcChip.bottom };
                                    DrawTextW(hdcMem, unit.isEngine ? L"\xE7C0" : L"\xE707", -1, &rcUIcon, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                                }

                                // Unit Name
                                SelectObject(hdcMem, pState->hFontSmall);
                                SetTextColor(hdcMem, isMissing ? RGB(255, 120, 120) : RGB(245, 245, 245));
                                std::wstring uDisplayName = isMissing ? (unit.szFileName + L" (Missing)") : unit.szFileName;
                                RECT rcUName = { rcChip.left + 24, rcChip.top, rcChip.right - 80, rcChip.bottom };
                                DrawTextW(hdcMem, uDisplayName.c_str(), -1, &rcUName, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

                                // Unit Flip Mode Pill
                                RECT rcFlipPill = { rcChip.right - 76, rcChip.top + 2, rcChip.right - 24, rcChip.bottom - 2 };
                                ClickControl ccUFlip = { ClickControl::BTN_UNIT_FLIP_TOGGLE, rcFlipPill, (int)p, u };
                                int idxUFlip = (int)pState->clickControls.size();
                                pState->clickControls.push_back(ccUFlip);
                                const wchar_t* ufStr = L"Auto";
                                if (unit.flipMode == PoolManager::UnitFlipMode::Forward) ufStr = L"▲ FWD";
                                else if (unit.flipMode == PoolManager::UnitFlipMode::Flipped) ufStr = L"▼ FLIP";
                                else if (unit.flipMode == PoolManager::UnitFlipMode::Random) ufStr = L"🔀 RND";
                                DrawModernBtn(hdcMem, rcFlipPill, ufStr, pState->hoveredControlIdx == idxUFlip, pState->pressedControlIdx == idxUFlip, false, pState->hFontBadge ? pState->hFontBadge : pState->hFontSmall);

                                // Unit Remove [✕]
                                RECT rcRem = { rcChip.right - 22, rcChip.top + 2, rcChip.right - 4, rcChip.bottom - 2 };
                                ClickControl ccRem = { ClickControl::BTN_UNIT_REMOVE, rcRem, (int)p, u };
                                int idxRem = (int)pState->clickControls.size();
                                pState->clickControls.push_back(ccRem);
                                DrawModernBtn(hdcMem, rcRem, L"✕", pState->hoveredControlIdx == idxRem, pState->pressedControlIdx == idxRem, false, pState->hFontBadge ? pState->hFontBadge : pState->hFontSmall);
                            }
                        }
                    }

                    bndY += cardH + 14;
                }

                if (pState->isUnitDragging && pState->unitDropTargetPool >= 0 && pState->unitDropTargetUnitIdx >= 0)
                {
                    DrawSolidYellowDropIndicator(hdcMem, pState->rcUnitDropIndicator);
                }

                pState->totalBindingsH = (bndY + pState->bindingsScrollY) - bindingsStartY + 12;

                SelectClipRgn(hdcMem, hRgnBindingsClip);
                DeleteObject(hRgnBindingsBoxClip);
            }

            SelectClipRgn(hdcMem, NULL);
            DeleteObject(hRgnBindingsClip);
            pState->m_bindingsScroll.Paint(hdcMem, CLR_INVALID, PoolTheme::GutterBackground);
        }

        // 1px App-Drawn Perimeter Border (seamlessly aligned with CustomTitleBar)
        if (!IsZoomed(hWnd))
        {
            COLORREF winBorderCol = RGB(78, 32, 38);
            HPEN hPenWin = CreatePen(PS_SOLID, 1, winBorderCol);
            HPEN hOldWinPen = (HPEN)SelectObject(hdcMem, hPenWin);

            // Left border (continues from title bar Y = 66)
            MoveToEx(hdcMem, 0, 66, NULL);
            LineTo(hdcMem, 0, h);

            // Right border (continues from title bar Y = 66)
            MoveToEx(hdcMem, w - 1, 66, NULL);
            LineTo(hdcMem, w - 1, h);

            // Bottom border
            MoveToEx(hdcMem, 0, h - 1, NULL);
            LineTo(hdcMem, w, h - 1);

            SelectObject(hdcMem, hOldWinPen);
            DeleteObject(hPenWin);
        }

        BitBlt(hdc, 0, 0, w, h, hdcMem, 0, 0, SRCCOPY);
        SelectObject(hdcMem, holdBmp);
        DeleteObject(hbm);
        DeleteDC(hdcMem);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_SETCURSOR:
    {
        if (pState && pState->activeTab == 0)
        {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hWnd, &pt);
            if (pState->isDraggingSplitter || PtInRect(&pState->rcSplitter, pt))
            {
                SetCursor(LoadCursor(NULL, IDC_SIZEWE));
                return TRUE;
            }
        }
        break;
    }

    case WM_MOUSEMOVE:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };

        // 0. Check splitter dragging
        if (pState->activeTab == 0 && pState->isDraggingSplitter)
        {
            int deltaX = pt.x - pState->dragSplitterStartX;
            int newW = pState->dragSidebarStartW + deltaX;
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);
            int minW = 280;
            int maxW = (std::max<int>)(280, (int)rcClient.right - 460);
            if (newW < minW) newW = minW;
            if (newW > maxW) newW = maxW;

            if (newW != pState->sidebarWidth)
            {
                pState->sidebarWidth = newW;
                InvalidateRect(hWnd, NULL, FALSE);
            }
            SetCursor(LoadCursor(NULL, IDC_SIZEWE));
            return 0;
        }

        if (PtInRect(&pState->rcSplitter, pt))
        {
            SetCursor(LoadCursor(NULL, IDC_SIZEWE));
        }

        // 0.5. Route mouse move to CustomScrollBars
        if (pState)
        {
            bool rep1 = pState->m_sidebarScroll.OnMouseMove(pt, hWnd);
            bool rep2 = (pState->activeTab == 0) ? (pState->m_editorScroll.OnMouseMove(pt, hWnd) || pState->m_pageScroll.OnMouseMove(pt, hWnd)) : pState->m_bindingsScroll.OnMouseMove(pt, hWnd);
            if (rep1 || rep2)
            {
                pState->sidebarScrollY = pState->m_sidebarScroll.GetPos();
                if (pState->activeTab == 0) {
                    pState->editorScrollY = pState->m_editorScroll.GetPos();
                    pState->pageScrollY = pState->m_pageScroll.GetPos();
                }
                else pState->bindingsScrollY = pState->m_bindingsScroll.GetPos();
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }

                // Tree Item Hover detection
        int oldHoverTree = pState->hoveredTreeItemIdx;
        pState->hoveredTreeItemIdx = -1;
        if (pt.x < pState->sidebarWidth)
        {
            for (size_t i = 0; i < pState->treeItems.size(); ++i)
            {
                if (PtInRect(&pState->treeItems[i].rcRow, pt))
                {
                    pState->hoveredTreeItemIdx = (int)i;
                    break;
                }
            }
        }
        if (oldHoverTree != pState->hoveredTreeItemIdx)
        {
            InvalidateRect(hWnd, NULL, FALSE);
        }

        // 1. Check if potential tree item drag crossed the 4px threshold
        if (pState->isPotentialTreeDrag && !pState->isTreeDragging)
        {
            if (abs(pt.x - pState->ptTreeDragStart.x) > 4 || abs(pt.y - pState->ptTreeDragStart.y) > 4)
            {
                pState->isTreeDragging = true;
                SetCursor(LoadCursor(NULL, IDC_SIZEALL));

                std::vector<DragGhostItem> ghostItems;
                if (pState->draggedTreeItemIdx >= 0 && pState->draggedTreeItemIdx < (int)pState->treeItems.size())
                {
                    const auto& tItem = pState->treeItems[pState->draggedTreeItemIdx];
                    DragGhostItem item;
                    item.type = GhostItemType::PoolCard;
                    item.name = (tItem.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER ? L"📁 " : L"🚆 ") + tItem.name;
                    item.subtitle = (tItem.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER ? tItem.category : (tItem.category.empty() ? L"(Root)" : tItem.category));
                    item.isEngine = (tItem.type == StudioDlgState::TreeExplorerItem::ITEM_TRAIN);
                    ghostItems.push_back(item);
                }

                POINT ptScreen = pt;
                ClientToScreen(hWnd, &ptScreen);
                FluentDragGhost::Show(hWnd, ptScreen, ghostItems);
            }
        }

        // 2. Active tree item dragging motion & drop targeting
        if (pState->isTreeDragging)
        {
            SetCursor(LoadCursor(NULL, IDC_SIZEALL));
            POINT ptScreen = pt;
            ClientToScreen(hWnd, &ptScreen);

            int targetFolder = -1;
            for (size_t i = 0; i < pState->treeItems.size(); ++i)
            {
                if (pState->treeItems[i].type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER &&
                    PtInRect(&pState->treeItems[i].rcRow, pt))
                {
                    targetFolder = (int)i;
                    break;
                }
            }
            pState->dropTargetTreeFolderIdx = targetFolder;

            FluentDragGhost::Move(ptScreen, true, L"Move into Folder");
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        // 3. Check start of blueprint pool drag
        if (pState->activeTab == 0 && pState->isPotentialBpPoolDrag && !pState->isBpPoolDragging)
        {
            if (abs(pt.x - pState->ptBpPoolDragStart.x) > 4 || abs(pt.y - pState->ptBpPoolDragStart.y) > 4)
            {
                pState->isBpPoolDragging = true;
                pState->draggingBpPoolIdx = pState->potentialBpPoolDragIdx;
                SetCursor(LoadCursor(NULL, IDC_SIZEALL));

                std::vector<DragGhostItem> ghostItems;
                if (pState->draggingBpPoolIdx >= 0 && pState->draggingBpPoolIdx < (int)pState->activeConfig.pools.size())
                {
                    const auto& pool = pState->activeConfig.pools[pState->draggingBpPoolIdx];
                    DragGhostItem item;
                    item.type = GhostItemType::PoolCard;
                    item.name = L"#" + std::to_wstring(pState->draggingBpPoolIdx + 1) + L"  " + pool.poolName;
                    item.subtitle = pool.role + L" (" + std::to_wstring(pool.minCount) + L"-" + std::to_wstring(pool.maxCount) + L")";
                    item.isEngine = (pool.unitType == L"Electric" || pool.unitType == L"Diesel" || pool.unitType == L"Steam");
                    ghostItems.push_back(item);
                }

                POINT ptScreen = pt;
                ClientToScreen(hWnd, &ptScreen);
                FluentDragGhost::Show(hWnd, ptScreen, ghostItems);
            }
        }

        // 4. Active blueprint pool dragging motion & drop targeting
        if (pState->activeTab == 0 && pState->isBpPoolDragging)
        {
            SetCursor(LoadCursor(NULL, IDC_SIZEALL));
            POINT ptScreen = pt;
            ClientToScreen(hWnd, &ptScreen);

            int targetSlot = -1;
            RECT rcInd = { 0, 0, 0, 0 };

            if (!pState->bpPoolCardHits.empty())
            {
                int cardCount = (int)pState->bpPoolCardHits.size();
                for (int i = 0; i < cardCount; ++i)
                {
                    const auto& ch = pState->bpPoolCardHits[i];
                    int midY = (ch.rcCard.top + ch.rcCard.bottom) / 2;
                    if (pt.y < midY)
                    {
                        targetSlot = i;
                        int indY = ch.rcCard.top - 6;
                        rcInd = { ch.rcCard.left, indY, ch.rcCard.right, indY + 4 };
                        break;
                    }
                }

                if (targetSlot == -1)
                {
                    targetSlot = cardCount;
                    const auto& lastCh = pState->bpPoolCardHits.back();
                    int indY = lastCh.rcCard.bottom + 4;
                    rcInd = { lastCh.rcCard.left, indY, lastCh.rcCard.right, indY + 4 };
                }
            }

            pState->bpPoolDropTargetIdx = targetSlot;
            pState->rcBpPoolDropIndicator = rcInd;

            FluentDragGhost::Move(ptScreen, true, L"Reorder Pool Sequence");
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        // 5. Check start of Tab 1 binding unit drag
        if (pState->activeTab == 1 && pState->isPotentialUnitDrag && !pState->isUnitDragging)
        {
            if (abs(pt.x - pState->ptUnitDragStart.x) > 4 || abs(pt.y - pState->ptUnitDragStart.y) > 4)
            {
                pState->isUnitDragging = true;
                SetCapture(hWnd);
                SetCursor(LoadCursor(NULL, IDC_SIZEALL));

                std::vector<DragGhostItem> ghostItems;
                if (pState->unitDragSourcePool >= 0 && pState->unitDragSourcePool < (int)pState->activeConfig.pools.size())
                {
                    const auto& bp = pState->activeConfig.pools[pState->unitDragSourcePool];
                    TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, pState->unitDragSourcePool, bp.poolName);
                    if (pBP && pState->unitDragSourceUnitIdx >= 0 && pState->unitDragSourceUnitIdx < (int)pBP->units.size())
                    {
                        const auto& u = pBP->units[pState->unitDragSourceUnitIdx];
                        DragGhostItem item;
                        item.name = u.szFileName;
                        item.subtitle = u.szFolder.empty() ? bp.poolName : u.szFolder;
                        item.isEngine = u.isEngine;
                        ghostItems.push_back(item);
                    }
                }

                POINT ptScreen = pt;
                ClientToScreen(hWnd, &ptScreen);
                FluentDragGhost::Show(hWnd, ptScreen, ghostItems);
            }
        }

        // 6. Active Tab 1 binding unit dragging motion & drop targeting
        if (pState->activeTab == 1 && pState->isUnitDragging)
        {
            SetCursor(LoadCursor(NULL, IDC_SIZEALL));
            POINT ptScreen = pt;
            ClientToScreen(hWnd, &ptScreen);

            int hitPool = -1;
            for (const auto& bch : pState->bindingPoolCardHits)
            {
                if (PtInRect(&bch.rcCard, pt))
                {
                    hitPool = bch.poolIdx;
                    break;
                }
            }

            if (hitPool != -1 && hitPool < (int)pState->activeConfig.pools.size())
            {
                RECT rcInd = { 0 };
                int dropIdx = GetBindingUnitDropTarget(pState, hitPool, pt, rcInd);
                pState->unitDropTargetPool = hitPool;
                pState->unitDropTargetUnitIdx = dropIdx;
                pState->rcUnitDropIndicator = rcInd;

                bool isSame = (pState->unitDragSourcePool == hitPool);
                const auto& pool = pState->activeConfig.pools[hitPool];
                std::wstring actionText = isSame ? L"Reorder in " + pool.poolName : L"Move to " + pool.poolName;
                FluentDragGhost::Move(ptScreen, true, actionText);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            else
            {
                pState->unitDropTargetPool = -1;
                pState->unitDropTargetUnitIdx = -1;
                pState->rcUnitDropIndicator = { 0, 0, 0, 0 };
                FluentDragGhost::Move(ptScreen, false);
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;
        }

        TRACKMOUSEEVENT tme = { 0 };
        tme.cbSize = sizeof(TRACKMOUSEEVENT);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hWnd;
        TrackMouseEvent(&tme);

        RECT rcClient;
        GetClientRect(hWnd, &rcClient);
        int h = rcClient.bottom;

        int newHover = -1;
        for (size_t i = 0; i < pState->clickControls.size(); ++i)
        {
            const auto& ctrl = pState->clickControls[i];
            if (PtInRect(&ctrl.rc, pt))
            {
                if (ctrl.rc.bottom > 112 && ctrl.rc.top < h)
                {
                    newHover = (int)i;
                    break;
                }
            }
        }

        if (newHover != pState->hoveredControlIdx)
        {
            pState->hoveredControlIdx = newHover;
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_MOUSELEAVE:
    {
        if (pState)
        {
            pState->m_sidebarScroll.OnMouseLeave(hWnd);
            if (pState->activeTab == 0)
            {
                pState->m_editorScroll.OnMouseLeave(hWnd);
                pState->m_pageScroll.OnMouseLeave(hWnd);
            }
            else
            {
                pState->m_bindingsScroll.OnMouseLeave(hWnd);
            }
            pState->hoveredControlIdx = -1;
            if (pState->repeatAction != ClickControl::NONE)
            {
                KillTimer(hWnd, TIMER_STUDIO_REPEAT_ID);
                if (GetCapture() == hWnd) ReleaseCapture();
                pState->repeatAction = ClickControl::NONE;
                pState->repeatPoolIdx = -1;
                pState->repeatHoldCount = 0;
            }
            pState->pressedControlIdx = -1;
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_TIMER:
    {
        if (wParam == 9003 && pState)
        {
            float target = pState->matchUntaggedByName ? 1.0f : 0.0f;
            float diff = target - pState->matchUntaggedAnim;
            if (fabsf(diff) <= 0.16f)
            {
                pState->matchUntaggedAnim = target;
                KillTimer(hWnd, 9003);
            }
            else
            {
                pState->matchUntaggedAnim += (diff > 0.0f ? 0.16f : -0.16f);
            }
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        if (wParam == CustomScrollBar::TIMER_ANIM_ID && pState)
        {
            bool update = false;
            update |= pState->m_sidebarScroll.OnTimer(hWnd);
            if (pState->activeTab == 0)
            {
                update |= pState->m_editorScroll.OnTimer(hWnd);
                update |= pState->m_pageScroll.OnTimer(hWnd);
            }
            else
            {
                update |= pState->m_bindingsScroll.OnTimer(hWnd);
            }
            if (update)
            {
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;
        }

        if (wParam == TIMER_STUDIO_REPEAT_ID && pState && pState->repeatAction != ClickControl::NONE)
        {
            pState->repeatHoldCount++;
            int step = 1;
            if (pState->repeatHoldCount > 15) step = 10;
            else if (pState->repeatHoldCount > 8) step = 5;

            ExecuteStudioStepAction(pState, pState->repeatAction, pState->repeatPoolIdx, step);
            SetTimer(hWnd, TIMER_STUDIO_REPEAT_ID, 60, NULL);
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        break;
    }

    case WM_LBUTTONDOWN:
    {
        SetFocus(hWnd);
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        RECT rcClient;
        GetClientRect(hWnd, &rcClient);
        int h = rcClient.bottom;

        // CustomScrollBar hit tests
        if (pState)
        {
            if (pState->m_sidebarScroll.OnLButtonDown(pt, hWnd))
            {
                pState->sidebarScrollY = pState->m_sidebarScroll.GetPos();
                InvalidateRect(hWnd, NULL, FALSE);
                return 0;
            }
            if (pState->activeTab == 0)
            {
                if (pState->m_editorScroll.OnLButtonDown(pt, hWnd))
                {
                    pState->editorScrollY = pState->m_editorScroll.GetPos();
                    InvalidateRect(hWnd, NULL, FALSE);
                    return 0;
                }
                if (pState->m_pageScroll.OnLButtonDown(pt, hWnd))
                {
                    pState->pageScrollY = pState->m_pageScroll.GetPos();
                    InvalidateRect(hWnd, NULL, FALSE);
                    return 0;
                }
            }
            else
            {
                if (pState->m_bindingsScroll.OnLButtonDown(pt, hWnd))
                {
                    pState->bindingsScrollY = pState->m_bindingsScroll.GetPos();
                    InvalidateRect(hWnd, NULL, FALSE);
                    return 0;
                }
            }
        }

        // Splitter initiation
        if (PtInRect(&pState->rcSplitter, pt))
        {
            pState->isDraggingSplitter = true;
            pState->dragSplitterStartX = pt.x;
            pState->dragSidebarStartW = pState->sidebarWidth;
            SetCapture(hWnd);
            SetCursor(LoadCursor(NULL, IDC_SIZEWE));
            InvalidateRect(hWnd, &pState->rcSplitter, FALSE);
            return 0;
        }

        pState->pressedControlIdx = -1;
        for (size_t i = 0; i < pState->clickControls.size(); ++i)
        {
            const auto& ctrl = pState->clickControls[i];
            if (PtInRect(&ctrl.rc, pt))
            {
                if (ctrl.rc.bottom > 112 && ctrl.rc.top < h)
                {
                    pState->pressedControlIdx = (int)i;
                    break;
                }
            }
        }

        if (pState->pressedControlIdx >= 0)
        {
            const auto& ctrl = pState->clickControls[pState->pressedControlIdx];
            if (ctrl.type == ClickControl::BTN_POOL_MIN_DEC ||
                ctrl.type == ClickControl::BTN_POOL_MIN_INC ||
                ctrl.type == ClickControl::BTN_POOL_MAX_DEC ||
                ctrl.type == ClickControl::BTN_POOL_MAX_INC ||
                ctrl.type == ClickControl::BTN_TOTAL_MIN_DEC ||
                ctrl.type == ClickControl::BTN_TOTAL_MIN_INC ||
                ctrl.type == ClickControl::BTN_TOTAL_MAX_DEC ||
                ctrl.type == ClickControl::BTN_TOTAL_MAX_INC)
            {
                pState->repeatAction = ctrl.type;
                pState->repeatPoolIdx = ctrl.index;
                pState->repeatHoldCount = 0;
                ExecuteStudioStepAction(pState, ctrl.type, ctrl.index, 1);
                SetCapture(hWnd);
                SetTimer(hWnd, TIMER_STUDIO_REPEAT_ID, 320, NULL);
                InvalidateRect(hWnd, NULL, FALSE);
                return 0;
            }
        }

        // Check potential drag on tree item
        if (pt.x < pState->sidebarWidth)
        {
            bool hitChildBtn = false;
            if (pState->pressedControlIdx >= 0)
            {
                auto t = pState->clickControls[pState->pressedControlIdx].type;
                if (t == ClickControl::BTN_NEW_BLUEPRINT || t == ClickControl::BTN_NEW_CATEGORY ||
                    t == ClickControl::BTN_OPEN_FOLDER || t == ClickControl::BTN_RESCAN ||
                    t == ClickControl::BTN_TREE_TOGGLE_ALL || t == ClickControl::TREE_CHEVRON_CLICK)
                {
                    hitChildBtn = true;
                }
            }

            if (!hitChildBtn)
            {
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    if (PtInRect(&pState->treeItems[i].rcRow, pt))
                    {
                        pState->isPotentialTreeDrag = true;
                        pState->draggedTreeItemIdx = (int)i;
                        pState->ptTreeDragStart = pt;
                        break;
                    }
                }
            }
        }

        // Check potential drag on Blueprint Pool card header
        if (pState->activeTab == 0 && pt.x >= pState->sidebarWidth + 6)
        {
            bool hitChildBtn = false;
            if (pState->pressedControlIdx >= 0)
            {
                auto t = pState->clickControls[pState->pressedControlIdx].type;
                if (t == ClickControl::BTN_POOL_RENAME || t == ClickControl::BTN_POOL_CLONE ||
                    t == ClickControl::BTN_POOL_UP || t == ClickControl::BTN_POOL_DOWN ||
                    t == ClickControl::BTN_POOL_DELETE || t == ClickControl::BTN_POOL_COLLAPSE_TOGGLE ||
                    t == ClickControl::BTN_POOL_MIN_DEC || t == ClickControl::BTN_POOL_MIN_INC ||
                    t == ClickControl::BTN_POOL_MIN_EDIT || t == ClickControl::BTN_POOL_MAX_DEC ||
                    t == ClickControl::BTN_POOL_MAX_INC || t == ClickControl::BTN_POOL_MAX_EDIT ||
                    t == ClickControl::BTN_POOL_FLIP_TOGGLE || t == ClickControl::BTN_POOL_EDIT ||
                    t == ClickControl::BTN_POOL_ROLE_PICK || t == ClickControl::BTN_POOL_MODE_TOGGLE)
                {
                    hitChildBtn = true;
                }
            }

            if (!hitChildBtn)
            {
                for (const auto& bch : pState->bpPoolCardHits)
                {
                    if (PtInRect(&bch.rcHeader, pt))
                    {
                        pState->isPotentialBpPoolDrag = true;
                        pState->potentialBpPoolDragIdx = bch.poolIdx;
                        pState->ptBpPoolDragStart = pt;
                        break;
                    }
                }
            }
        }

        // Check potential drag on Binding Unit Chips (Tab 1)
        if (pState->hEditBpName && IsWindow(pState->hEditBpName)) {
            ShowWindow(pState->hEditBpName, SW_HIDE);
            ShowWindow(pState->hEditBpId, SW_HIDE);
            ShowWindow(pState->hEditBpType, SW_HIDE);
            ShowWindow(pState->hEditBpCategory, SW_HIDE);
            ShowWindow(pState->hEditBpSpeed, SW_HIDE);
            ShowWindow(pState->hEditBpPerf, SW_HIDE);
            ShowWindow(pState->hEditBpDesc, SW_HIDE);
        }
        if (pState->activeTab == 1)
        {
            bool hitChildBtn = false;
            if (pState->pressedControlIdx >= 0)
            {
                auto t = pState->clickControls[pState->pressedControlIdx].type;
                if (t == ClickControl::BTN_UNIT_REMOVE || t == ClickControl::BTN_UNIT_FLIP_TOGGLE ||
                    t == ClickControl::BTN_BIND_POOL_COLLAPSE_TOGGLE || t == ClickControl::BTN_BIND_POOL_MODE_TOGGLE ||
                    t == ClickControl::BTN_BIND_POOL_CLEAR_UNITS || t == ClickControl::BTN_BIND_SMART_MATCH ||
                    t == ClickControl::BTN_BIND_SAVE || t == ClickControl::BTN_BIND_OPEN_FOLDER)
                {
                    hitChildBtn = true;
                }
            }

            if (!hitChildBtn)
            {
                for (const auto& uch : pState->bindingUnitChipHits)
                {
                    if (PtInRect(&uch.rcChip, pt))
                    {
                        pState->isPotentialUnitDrag = true;
                        pState->isUnitDragging = false;
                        pState->ptUnitDragStart = pt;
                        pState->unitDragSourcePool = uch.poolIdx;
                        pState->unitDragSourceUnitIdx = uch.unitIdx;
                        break;
                    }
                }
            }
        }

        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    }

    case WM_LBUTTONUP:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };

        if (pState)
        {
            bool rep1 = pState->m_sidebarScroll.OnLButtonUp(pt, hWnd);
            bool rep2 = (pState->activeTab == 0) ? (pState->m_editorScroll.OnLButtonUp(pt, hWnd) || pState->m_pageScroll.OnLButtonUp(pt, hWnd)) : pState->m_bindingsScroll.OnLButtonUp(pt, hWnd);
            if (rep1 || rep2)
            {
                pState->sidebarScrollY = pState->m_sidebarScroll.GetPos();
                if (pState->activeTab == 0) {
                    pState->editorScrollY = pState->m_editorScroll.GetPos();
                    pState->pageScrollY = pState->m_pageScroll.GetPos();
                }
                else pState->bindingsScrollY = pState->m_bindingsScroll.GetPos();
                InvalidateRect(hWnd, NULL, FALSE);
            }
        }

        if (pState->isDraggingSplitter)
        {
            pState->isDraggingSplitter = false;
            if (GetCapture() == hWnd) ReleaseCapture();
            SetCursor(LoadCursor(NULL, IDC_ARROW));
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        if (pState->repeatAction != ClickControl::NONE)
        {
            KillTimer(hWnd, TIMER_STUDIO_REPEAT_ID);
            if (GetCapture() == hWnd) ReleaseCapture();
            pState->repeatAction = ClickControl::NONE;
            pState->repeatPoolIdx = -1;
            pState->repeatHoldCount = 0;
            pState->pressedControlIdx = -1;
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }

        if (pState->isTreeDragging)
        {
            pState->isTreeDragging = false;
            pState->isPotentialTreeDrag = false;
            FluentDragGhost::Hide();
            SetCursor(LoadCursor(NULL, IDC_ARROW));
            if (GetCapture() == hWnd) ReleaseCapture();

            int srcIdx = pState->draggedTreeItemIdx;
            int dstFolderIdx = pState->dropTargetTreeFolderIdx;

            if (srcIdx >= 0 && srcIdx < (int)pState->treeItems.size() &&
                dstFolderIdx >= 0 && dstFolderIdx < (int)pState->treeItems.size())
            {
                const auto& srcItem = pState->treeItems[srcIdx];
                const auto& dstItem = pState->treeItems[dstFolderIdx];

                if (dstItem.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER)
                {
                    std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
                    std::wstring targetCat = dstItem.category;
                    std::wstring targetDir = root + (targetCat.empty() ? L"" : (L"\\" + targetCat));

                    try
                    {
                        fs::path srcP(srcItem.fullPath);
                        if (fs::exists(srcP))
                        {
                            std::wstring leaf = srcP.filename().wstring();
                            fs::path destP = fs::path(targetDir) / leaf;

                            if (srcItem.type == StudioDlgState::TreeExplorerItem::ITEM_TRAIN)
                            {
                                if (srcP.parent_path() != fs::path(targetDir))
                                {
                                    if (fs::exists(destP))
                                    {
                                        int copyIdx = 1;
                                        while (fs::exists(destP))
                                        {
                                            std::wstring newLeaf = leaf + L"_" + std::to_wstring(copyIdx);
                                            destP = fs::path(targetDir) / newLeaf;
                                            copyIdx++;
                                        }
                                    }
                                    fs::rename(srcP, destP);
                                    TrainConfigManager::ScanTrainConfigs();
                                    pState->RefreshCategoryOrder();
                                    pState->selectedCategory = targetCat;
                                    InvalidateRect(hWnd, NULL, FALSE);
                                }
                            }
                            else if (srcItem.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER)
                            {
                                if (targetCat.find(srcItem.category) != 0 && srcP != fs::path(targetDir))
                                {
                                    if (fs::exists(destP))
                                    {
                                        int copyIdx = 1;
                                        while (fs::exists(destP))
                                        {
                                            std::wstring newLeaf = leaf + L"_" + std::to_wstring(copyIdx);
                                            destP = fs::path(targetDir) / newLeaf;
                                            copyIdx++;
                                        }
                                    }
                                    fs::rename(srcP, destP);
                                    TrainConfigManager::ScanTrainConfigs();
                                    pState->RefreshCategoryOrder();
                                    pState->selectedCategory = targetCat + L"\\" + leaf;
                                    InvalidateRect(hWnd, NULL, FALSE);
                                }
                            }
                        }
                    }
                    catch (...) {}
                }
            }

            pState->draggedTreeItemIdx = -1;
            pState->dropTargetTreeFolderIdx = -1;
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        pState->isPotentialTreeDrag = false;

        if (pState->activeTab == 0 && pState->isBpPoolDragging)
        {
            pState->isBpPoolDragging = false;
            pState->isPotentialBpPoolDrag = false;
            FluentDragGhost::Hide();
            SetCursor(LoadCursor(NULL, IDC_ARROW));

            int src = pState->draggingBpPoolIdx;
            int dst = pState->bpPoolDropTargetIdx;

            if (src >= 0 && src < (int)pState->activeConfig.pools.size() && dst >= 0 && dst <= (int)pState->activeConfig.pools.size())
            {
                if (dst > src) dst--;
                if (src != dst)
                {
                    auto item = pState->activeConfig.pools[src];
                    pState->activeConfig.pools.erase(pState->activeConfig.pools.begin() + src);
                    pState->activeConfig.pools.insert(pState->activeConfig.pools.begin() + dst, item);

                    pState->activeConfig.sequence.clear();
                    for (const auto& p : pState->activeConfig.pools) {
                        pState->activeConfig.sequence.push_back(p.poolName);
                    }

                    if (src < (int)pState->activeBinding.pools.size())
                    {
                        auto bItem = pState->activeBinding.pools[src];
                        pState->activeBinding.pools.erase(pState->activeBinding.pools.begin() + src);
                        int finalDstB = (std::min<int>)(dst, (int)pState->activeBinding.pools.size());
                        pState->activeBinding.pools.insert(pState->activeBinding.pools.begin() + finalDstB, bItem);
                        pState->isDirtyBindings = true;
                    }
                }
            }

            pState->draggingBpPoolIdx = -1;
            pState->bpPoolDropTargetIdx = -1;
            pState->rcBpPoolDropIndicator = { 0, 0, 0, 0 };
            pState->pressedControlIdx = -1;
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        pState->isPotentialBpPoolDrag = false;

        // Handle Active Unit Drag Drop (Tab 1)
        if (pState->activeTab == 1 && pState->isUnitDragging)
        {
            int srcPool = pState->unitDragSourcePool;
            int srcUnit = pState->unitDragSourceUnitIdx;
            int dstPool = pState->unitDropTargetPool;
            int dstUnit = pState->unitDropTargetUnitIdx;

            pState->isPotentialUnitDrag = false;
            pState->isUnitDragging = false;
            pState->unitDragSourcePool = -1;
            pState->unitDragSourceUnitIdx = -1;
            pState->unitDropTargetPool = -1;
            pState->unitDropTargetUnitIdx = -1;
            pState->rcUnitDropIndicator = { 0, 0, 0, 0 };

            FluentDragGhost::Hide();
            if (GetCapture() == hWnd) ReleaseCapture();
            SetCursor(LoadCursor(NULL, IDC_ARROW));

            if (srcPool >= 0 && srcPool < (int)pState->activeConfig.pools.size() &&
                dstPool >= 0 && dstPool < (int)pState->activeConfig.pools.size() &&
                dstUnit >= 0)
            {
                const auto& srcBPName = pState->activeConfig.pools[srcPool].poolName;
                const auto& dstBPName = pState->activeConfig.pools[dstPool].poolName;

                auto* pSrcBP = GetBindingPoolByIndex(pState->activeBinding, srcPool, srcBPName);
                auto* pDstBP = GetBindingPoolByIndex(pState->activeBinding, dstPool, dstBPName);

                if (pSrcBP && pDstBP && srcUnit >= 0 && srcUnit < (int)pSrcBP->units.size())
                {
                    auto movingUnit = pSrcBP->units[srcUnit];
                    pSrcBP->units.erase(pSrcBP->units.begin() + srcUnit);

                    int finalDst = dstUnit;
                    if (srcPool == dstPool && srcUnit < dstUnit)
                    {
                        finalDst--;
                    }
                    if (finalDst < 0) finalDst = 0;
                    if (finalDst > (int)pDstBP->units.size()) finalDst = (int)pDstBP->units.size();

                    pDstBP->units.insert(pDstBP->units.begin() + finalDst, movingUnit);
                    pState->isDirtyBindings = true;
                }
            }

            pState->pressedControlIdx = -1;
            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        pState->isPotentialUnitDrag = false;

        if (pState->pressedControlIdx >= 0 && pState->pressedControlIdx < (int)pState->clickControls.size())
        {
            const auto& ctrl = pState->clickControls[pState->pressedControlIdx];
            if (PtInRect(&ctrl.rc, pt))
            {
                switch (ctrl.type)
                {
                case ClickControl::BTN_CAT_COLLAPSE_TOGGLE:
                {
                    if (pState->collapsedCategories.find(ctrl.tag) != pState->collapsedCategories.end())
                    {
                        pState->collapsedCategories.erase(ctrl.tag);
                    }
                    else
                    {
                        pState->collapsedCategories.insert(ctrl.tag);
                    }
                    pState->selectedCategory = ctrl.tag;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::TREE_ROW_CLICK:
                {
                    int itemIdx = ctrl.index;
                    if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
                    {
                        const auto& item = pState->treeItems[itemIdx];
                        if (item.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER)
                        {
                            pState->selectedCategory = item.category;
                            pState->selectedConfigIdx = -1;
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                        else if (item.type == StudioDlgState::TreeExplorerItem::ITEM_TRAIN)
                        {
                            pState->SyncActiveConfigFromFields();
                            int cIdx = item.configIndex;
                            if (cIdx >= 0 && cIdx < (int)TrainConfigManager::g_LoadedConfigsCache.size())
                            {
                                pState->selectedConfigIdx = cIdx;
                                pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[cIdx];
                                SyncBlueprintEditsFromConfig(pState);
                                pState->selectedCategory = pState->activeConfig.category;
                                TrainConfigManager::LoadTrainBinding(pState->activeConfig, pState->activeBinding);
                                pState->PopulateFieldsFromActiveConfig();
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                    }
                    break;
                }
                case ClickControl::TREE_CHEVRON_CLICK:
                {
                    int itemIdx = ctrl.index;
                    if (itemIdx >= 0 && itemIdx < (int)pState->treeItems.size())
                    {
                        const auto& item = pState->treeItems[itemIdx];
                        if (item.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER)
                        {
                            if (pState->collapsedCategories.count(item.category) > 0)
                            {
                                pState->collapsedCategories.erase(item.category);
                            }
                            else
                            {
                                pState->collapsedCategories.insert(item.category);
                            }
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_TREE_TOGGLE_ALL:
                {
                    if (pState->collapsedCategories.empty())
                    {
                        for (const auto& c : pState->categoryOrder)
                        {
                            pState->collapsedCategories.insert(c);
                        }
                    }
                    else
                    {
                        pState->collapsedCategories.clear();
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::CONFIG_ITEM_CLICK:
                {
                    pState->SyncActiveConfigFromFields();
                    int idx = ctrl.index;
                    if (idx >= 0 && idx < (int)TrainConfigManager::g_LoadedConfigsCache.size())
                    {
                        pState->selectedConfigIdx = idx;
                        pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[idx];
                        SyncBlueprintEditsFromConfig(pState);
                        pState->selectedCategory = pState->activeConfig.category;
                        TrainConfigManager::LoadTrainBinding(pState->activeConfig, pState->activeBinding);
                        pState->PopulateFieldsFromActiveConfig();
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_NEW_CATEGORY:
                {
                    std::wstring newName;
                    std::wstring promptMsg = L"Enter new folder name:\n(To create a subfolder, use Path\\Subpath or click '+ Sub' on any folder card)";
                    if (ShowStudioPrompt(hWnd, L"New Category Folder", promptMsg.c_str(), L"", newName))
                    {
                        if (!newName.empty())
                        {
                            std::replace(newName.begin(), newName.end(), L'/', L'\\');
                            std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
                            try { fs::create_directories(root + L"\\" + newName); } catch (...) {}
                            TrainConfigManager::ScanTrainConfigs();
                            pState->RefreshCategoryOrder();
                            pState->selectedCategory = newName;
                            pState->selectedConfigIdx = -1;
                            pState->activeConfig = TrainConfigManager::TrainConfig();
                            SyncBlueprintEditsFromConfig(pState);
                            pState->activeConfig.category = newName;
                            pState->activeBinding = TrainConfigManager::TrainBinding();
                            pState->PopulateFieldsFromActiveConfig();
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_CAT_ADD_SUB:
                {
                    std::wstring parentCat = ctrl.tag;
                    std::wstring newSub;
                    if (ShowStudioPrompt(hWnd, L"New Subfolder", (L"Enter subfolder name inside '" + parentCat + L"':").c_str(), L"", newSub))
                    {
                        if (!newSub.empty())
                        {
                            std::replace(newSub.begin(), newSub.end(), L'/', L'\\');
                            std::wstring fullCat = parentCat + L"\\" + newSub;
                            std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
                            try { fs::create_directories(root + L"\\" + fullCat); } catch (...) {}

                            TrainConfigManager::ScanTrainConfigs();
                            pState->collapsedCategories.erase(parentCat); // Ensure parent is expanded
                            pState->RefreshCategoryOrder();
                            pState->selectedCategory = fullCat;
                            pState->selectedConfigIdx = -1;
                            pState->activeConfig = TrainConfigManager::TrainConfig();
                            SyncBlueprintEditsFromConfig(pState);
                            pState->activeConfig.category = fullCat;
                            pState->activeBinding = TrainConfigManager::TrainBinding();
                            pState->PopulateFieldsFromActiveConfig();
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_CAT_RENAME:
                {
                    std::wstring oldCat = ctrl.tag;
                    std::wstring oldLeaf = oldCat;
                    size_t lastSlash = oldCat.rfind(L'\\');
                    if (lastSlash != std::wstring::npos) oldLeaf = oldCat.substr(lastSlash + 1);

                    std::wstring newLeaf;
                    if (ShowStudioPrompt(hWnd, L"Rename Folder", L"Enter new name for folder:", oldLeaf, newLeaf))
                    {
                        if (!newLeaf.empty() && newLeaf != oldLeaf)
                        {
                            std::replace(newLeaf.begin(), newLeaf.end(), L'/', L'\\');
                            std::wstring newCat = (lastSlash != std::wstring::npos) ? (oldCat.substr(0, lastSlash + 1) + newLeaf) : newLeaf;
                            std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
                            std::wstring oldPath = root + L"\\" + oldCat;
                            std::wstring newPath = root + L"\\" + newCat;
                            try
                            {
                                if (fs::exists(oldPath)) fs::rename(oldPath, newPath);
                                else fs::create_directories(newPath);
                            }
                            catch (...) {}

                            TrainConfigManager::ScanTrainConfigs();
                            for (auto& c : pState->categoryOrder)
                            {
                                if (c == oldCat) c = newCat;
                            }
                            pState->RefreshCategoryOrder();
                            pState->selectedCategory = newCat;
                            if (pState->activeConfig.category == oldCat)
                            {
                                pState->activeConfig.category = newCat;
                                pState->PopulateFieldsFromActiveConfig();
                            }
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_CAT_CLONE:
                {
                    std::wstring srcCat = ctrl.tag;
                    std::wstring root = TrainConfigManager::GetTrainConfigsRootDir();
                    std::wstring baseCopy = srcCat + L"_Copy";
                    std::wstring candidate = baseCopy;
                    int copyNum = 2;
                    while (fs::exists(root + L"\\" + candidate))
                    {
                        candidate = baseCopy + L"_" + std::to_wstring(copyNum++);
                    }
                    std::wstring srcDir = root + L"\\" + srcCat;
                    std::wstring dstDir = root + L"\\" + candidate;
                    try
                    {
                        fs::create_directories(dstDir);
                        if (fs::exists(srcDir))
                        {
                            for (const auto& entry : fs::directory_iterator(srcDir))
                            {
                                if (entry.is_regular_file())
                                {
                                    std::wstring ext = entry.path().extension().wstring();
                                    std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
                                    if (ext == L".train" || ext == L".config")
                                    {
                                        TrainConfigManager::TrainConfig cfg;
                                        if (TrainConfigManager::LoadTrainConfig(entry.path().wstring(), cfg))
                                        {
                                            cfg.category = candidate;
                                            std::wstring newFilePath = dstDir + L"\\" + entry.path().filename().wstring();
                                            cfg.filePath = newFilePath;
                                            cfg.relativePath = candidate + L"\\" + entry.path().filename().wstring();
                                            TrainConfigManager::SaveTrainConfig(newFilePath, cfg);
                                        }
                                    }
                                }
                            }
                        }
                    }
                    catch (...) {}

                    TrainConfigManager::ScanTrainConfigs();
                    pState->RefreshCategoryOrder();
                    pState->selectedCategory = candidate;
                    pState->selectedConfigIdx = -1;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_CAT_UP:
                {
                    int catIdx = ctrl.index;
                    if (catIdx > 0 && catIdx < (int)pState->categoryOrder.size())
                    {
                        std::swap(pState->categoryOrder[catIdx], pState->categoryOrder[catIdx - 1]);
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_CAT_DOWN:
                {
                    int catIdx = ctrl.index;
                    if (catIdx >= 0 && catIdx + 1 < (int)pState->categoryOrder.size())
                    {
                        std::swap(pState->categoryOrder[catIdx], pState->categoryOrder[catIdx + 1]);
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_CAT_DELETE:
                case ClickControl::BTN_DELETE_CATEGORY:
                {
                    std::wstring delCat = !ctrl.tag.empty() ? ctrl.tag : pState->selectedCategory;
                    if (!delCat.empty())
                    {
                        std::wstring catDir = TrainConfigManager::GetTrainConfigsRootDir() + L"\\" + delCat;
                        int res = ShowModernMessageBox(hWnd, (L"Are you sure you want to delete the folder '" + delCat + L"' and all blueprints/subfolders within it?\n\n" + catDir).c_str(), L"Delete Folder", MB_YESNO | MB_ICONWARNING);
                        if (res == IDYES)
                        {
                            try { fs::remove_all(catDir); } catch (...) {}
                            TrainConfigManager::ScanTrainConfigs();
                            pState->RefreshCategoryOrder();
                            pState->selectedConfigIdx = -1;
                            if (!pState->categoryOrder.empty())
                            {
                                pState->selectedCategory = pState->categoryOrder[0];
                            }
                            else
                            {
                                pState->selectedCategory = L"";
                                pState->activeConfig = TrainConfigManager::TrainConfig();
                                SyncBlueprintEditsFromConfig(pState);
                                pState->activeBinding = TrainConfigManager::TrainBinding();
                                pState->PopulateFieldsFromActiveConfig();
                            }
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_NEW_BLUEPRINT:
                {
                    pState->SyncActiveConfigFromFields();
                    std::wstring cat = pState->selectedCategory;
                    if (cat.empty())
                    {
                        auto cats = TrainConfigManager::GetCategories();
                        if (!cats.empty()) cat = cats[0];
                        else cat = L"Express";
                    }

                    std::wstring newID;
                    if (ShowStudioPrompt(hWnd, L"New Train Blueprint", L"Enter unique Train ID (without spaces):", L"", newID))
                    {
                        if (!newID.empty())
                        {
                            std::replace(newID.begin(), newID.end(), L' ', L'_');
                            TrainConfigManager::TrainConfig cfg;
                            cfg.id = newID;
                            cfg.name = newID;
                            cfg.category = cat;
                            cfg.trainType = L"LocomotiveHauled";
                            cfg.maxSpeedKmph = 130.0;
                            cfg.minLength = 12;
                            cfg.maxLength = 24;
                            cfg.description = L"Consist blueprint for " + newID;

                            TrainConfigManager::TrainBlueprintPool p1;
                            p1.poolName = L"Lead_Locomotive";
                            p1.role = L"LeadLoco";
                            p1.unitType = L"Electric";
                            p1.filterTag = L"";
                            p1.minCount = 1; p1.maxCount = 1;
                            cfg.pools.push_back(p1);
                            cfg.sequence.push_back(p1.poolName);

                            TrainConfigManager::TrainBlueprintPool p2;
                            p2.poolName = L"Coaches";
                            p2.role = L"Passenger";
                            p2.unitType = L"Passenger";
                            p2.filterTag = L"";
                            p2.minCount = 8; p2.maxCount = 16;
                            cfg.pools.push_back(p2);
                            cfg.sequence.push_back(p2.poolName);

                            std::wstring trainFolder = TrainConfigManager::SanitizeFileName(cfg.name);
                            std::wstring trainDir = TrainConfigManager::GetTrainConfigsRootDir() + L"\\" + cat + L"\\" + trainFolder;
                            try { fs::create_directories(trainDir); } catch (...) {}
                            std::wstring fileName = trainFolder + L".train";
                            std::wstring filePath = trainDir + L"\\" + fileName;
                            cfg.filePath = filePath;
                            cfg.relativePath = cat + L"\\" + trainFolder + L"\\" + fileName;
                            TrainConfigManager::SaveTrainConfig(filePath, cfg);
                            TrainConfigManager::ScanTrainConfigs();

                            pState->selectedCategory = cat;
                            for (size_t i = 0; i < TrainConfigManager::g_LoadedConfigsCache.size(); ++i)
                            {
                                if (TrainConfigManager::g_LoadedConfigsCache[i].id == newID)
                                {
                                    pState->selectedConfigIdx = (int)i;
                                    pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[i];
                                    SyncBlueprintEditsFromConfig(pState);
                                    TrainConfigManager::LoadTrainBinding(pState->activeConfig, pState->activeBinding);
                                    pState->PopulateFieldsFromActiveConfig();
                                    break;
                                }
                            }
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_CLONE_BLUEPRINT:
                {
                    if (pState->selectedConfigIdx >= 0 && pState->selectedConfigIdx < (int)TrainConfigManager::g_LoadedConfigsCache.size())
                    {
                        const auto& cur = TrainConfigManager::g_LoadedConfigsCache[pState->selectedConfigIdx];
                        std::wstring newID;
                        if (ShowStudioPrompt(hWnd, L"Clone Train Blueprint", L"Enter new unique Train ID for cloned blueprint (no spaces):", cur.id + L"_COPY", newID))
                        {
                            if (!newID.empty())
                            {
                                TrainConfigManager::TrainConfig cfg = cur;
                                cfg.id = newID;
                                cfg.name = cur.name + L" (Copy)";

                                std::wstring trainFolder = TrainConfigManager::SanitizeFileName(cfg.name);
                                std::wstring trainDir = TrainConfigManager::GetTrainConfigsRootDir() + L"\\" + cfg.category + L"\\" + trainFolder;
                                try { fs::create_directories(trainDir); } catch (...) {}
                                std::wstring fileName = trainFolder + L".train";
                                std::wstring filePath = trainDir + L"\\" + fileName;
                                cfg.filePath = filePath;
                                cfg.relativePath = cfg.category + L"\\" + trainFolder + L"\\" + fileName;

                                TrainConfigManager::SaveTrainConfig(filePath, cfg);

                                // Clone bindings if present
                                TrainConfigManager::TrainBinding srcBinding;
                                if (TrainConfigManager::LoadTrainBinding(cur, srcBinding))
                                {
                                    srcBinding.trainID = cfg.id;
                                    srcBinding.configName = cfg.name;
                                    TrainConfigManager::SaveTrainBinding(cfg, srcBinding);
                                }

                                TrainConfigManager::ScanTrainConfigs();

                                for (size_t i = 0; i < TrainConfigManager::g_LoadedConfigsCache.size(); ++i)
                                {
                                    if (TrainConfigManager::g_LoadedConfigsCache[i].id == newID)
                                    {
                                        pState->selectedConfigIdx = (int)i;
                                        pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[i];
                                        SyncBlueprintEditsFromConfig(pState);
                                        TrainConfigManager::LoadTrainBinding(pState->activeConfig, pState->activeBinding);
                                        pState->PopulateFieldsFromActiveConfig();
                                        break;
                                    }
                                }
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                    }
                    break;
                }
                case ClickControl::BTN_DELETE_BLUEPRINT:
                {
                    if (pState->selectedConfigIdx >= 0 && pState->selectedConfigIdx < (int)TrainConfigManager::g_LoadedConfigsCache.size())
                    {
                        const auto& cur = TrainConfigManager::g_LoadedConfigsCache[pState->selectedConfigIdx];
                        int res = ShowModernMessageBox(hWnd, (L"Are you sure you want to permanently delete this .train blueprint?\n\n" + cur.filePath).c_str(), L"Delete Blueprint", MB_YESNO | MB_ICONWARNING);
                        if (res == IDYES)
                        {
                            try
                            {
                                fs::path p(cur.filePath);
                                if (p.has_parent_path() && p.parent_path() != fs::path(TrainConfigManager::GetTrainConfigsRootDir()) && p.parent_path().parent_path() != fs::path(TrainConfigManager::GetTrainConfigsRootDir()))
                                {
                                    // Train has its own dedicated folder (Category / TrainFolder / file.train)
                                    fs::remove_all(p.parent_path());
                                }
                                else
                                {
                                    DeleteFileW(cur.filePath.c_str());
                                    std::wstring bPath = TrainConfigManager::GetBindingFilePathForConfig(cur);
                                    DeleteFileW(bPath.c_str());
                                }
                            }
                            catch (...)
                            {
                                DeleteFileW(cur.filePath.c_str());
                            }

                            TrainConfigManager::ScanTrainConfigs();
                            pState->selectedConfigIdx = -1;
                            for (size_t i = 0; i < TrainConfigManager::g_LoadedConfigsCache.size(); ++i)
                            {
                                if (TrainConfigManager::g_LoadedConfigsCache[i].category == pState->selectedCategory)
                                {
                                    pState->selectedConfigIdx = (int)i;
                                    pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[i];
                                    SyncBlueprintEditsFromConfig(pState);
                                    TrainConfigManager::LoadTrainBinding(pState->activeConfig, pState->activeBinding);
                                    pState->PopulateFieldsFromActiveConfig();
                                    break;
                                }
                            }
                            if (pState->selectedConfigIdx == -1)
                            {
                                pState->activeConfig = TrainConfigManager::TrainConfig();
                                SyncBlueprintEditsFromConfig(pState);
                                pState->activeBinding = TrainConfigManager::TrainBinding();
                                pState->PopulateFieldsFromActiveConfig();
                            }
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_OPEN_FOLDER:
                {
                    std::wstring dir = TrainConfigManager::GetTrainConfigsRootDir();
                    if (!pState->selectedCategory.empty())
                    {
                        std::wstring sub = dir + L"\\" + pState->selectedCategory;
                        if (fs::exists(sub)) dir = sub;
                    }
                    ShellExecuteW(NULL, L"open", dir.c_str(), NULL, NULL, SW_SHOWNORMAL);
                    break;
                }
                case ClickControl::BTN_RESCAN:
                {
                    TrainConfigManager::ScanTrainConfigs();
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_ADD_POOL_TO_RAKE:
                {
                    // Instant pool addition without popup
                    int poolNum = 1;
                    std::wstring candidate;
                    while (true)
                    {
                        candidate = L"Pool_" + std::to_wstring(poolNum);
                        bool exists = false;
                        for (const auto& p : pState->activeConfig.pools)
                        {
                            if (_wcsicmp(p.poolName.c_str(), candidate.c_str()) == 0)
                            {
                                exists = true;
                                break;
                            }
                        }
                        if (!exists) break;
                        poolNum++;
                    }

                    TrainConfigManager::TrainBlueprintPool bp;
                    bp.poolName = candidate;
                    bp.role = L"Coach";
                    bp.unitType = L"Passenger";
                    bp.minCount = 1;
                    bp.maxCount = 4;
                    pState->activeConfig.pools.push_back(bp);
                    pState->activeConfig.sequence.push_back(candidate);
                    TrainConfigManager::TrainBindingPool bnd;
                    bnd.poolName = candidate;
                    pState->activeBinding.pools.push_back(bnd);
                    pState->isDirtyBindings = true;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_POOL_COLLAPSE_TOGGLE:
                {
                    int p = ctrl.index;
                    if (pState->collapsedBlueprintPools.find(p) != pState->collapsedBlueprintPools.end())
                    {
                        pState->collapsedBlueprintPools.erase(p);
                    }
                    else
                    {
                        pState->collapsedBlueprintPools.insert(p);
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_POOL_ROLE_PICK:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        std::vector<DatabaseManager::BlueprintRoleItem> dbRoles;
                        DatabaseManager::LoadBlueprintRoles(dbRoles);

                        std::map<std::wstring, std::vector<DatabaseManager::BlueprintRoleItem>> catGroups;
                        for (const auto& r : dbRoles)
                        {
                            catGroups[r.category].push_back(r);
                        }

                        std::vector<ContextMenuItem> menuItems;
                        int roleCmdBase = 1000;
                        std::map<int, std::wstring> cmdToRoleName;

                        // 1. Locomotives & Cabs
                        if (catGroups.find(L"Locomotives & Cabs") != catGroups.end())
                        {
                            std::vector<ContextMenuItem> locoSub;
                            for (const auto& r : catGroups[L"Locomotives & Cabs"])
                            {
                                int cmdId = roleCmdBase++;
                                cmdToRoleName[cmdId] = r.roleName;
                                std::wstring icon = (pool.role == r.roleName ? L"\xE73E" : L"\xE7C0");
                                locoSub.push_back(ContextMenuItem::Action(cmdId, icon, r.roleName));
                            }
                            menuItems.push_back(ContextMenuItem::SubMenu(L"\xE7C0", L"Locomotives & Cabs", locoSub));
                        }

                        // 2. Coaches
                        if (catGroups.find(L"Coaches") != catGroups.end())
                        {
                            std::vector<ContextMenuItem> coachSub;
                            for (const auto& r : catGroups[L"Coaches"])
                            {
                                int cmdId = roleCmdBase++;
                                cmdToRoleName[cmdId] = r.roleName;
                                std::wstring icon = (pool.role == r.roleName ? L"\xE73E" : L"\xE7C0");
                                coachSub.push_back(ContextMenuItem::Action(cmdId, icon, r.roleName));
                            }
                            menuItems.push_back(ContextMenuItem::SubMenu(L"\xE7C0", L"Passenger Coaches", coachSub));
                        }

                        // 3. Freight
                        if (catGroups.find(L"Freight") != catGroups.end())
                        {
                            std::vector<ContextMenuItem> freightSub;
                            for (const auto& r : catGroups[L"Freight"])
                            {
                                int cmdId = roleCmdBase++;
                                cmdToRoleName[cmdId] = r.roleName;
                                std::wstring icon = (pool.role == r.roleName ? L"\xE73E" : L"\xE7B8");
                                freightSub.push_back(ContextMenuItem::Action(cmdId, icon, r.roleName));
                            }
                            menuItems.push_back(ContextMenuItem::SubMenu(L"\xE7B8", L"Freight Stock", freightSub));
                        }

                        // 4. Custom / Other categories
                        for (const auto& pair : catGroups)
                        {
                            if (pair.first != L"Locomotives & Cabs" && pair.first != L"Coaches" && pair.first != L"Freight")
                            {
                                std::vector<ContextMenuItem> otherSub;
                                for (const auto& r : pair.second)
                                {
                                    int cmdId = roleCmdBase++;
                                    cmdToRoleName[cmdId] = r.roleName;
                                    std::wstring icon = (pool.role == r.roleName ? L"\xE73E" : L"\xE77B");
                                    otherSub.push_back(ContextMenuItem::Action(cmdId, icon, r.roleName));
                                }
                                menuItems.push_back(ContextMenuItem::SubMenu(L"\xE77B", pair.first, otherSub));
                            }
                        }

                        // 5. Delete Role from DB Submenu
                        int delCmdBase = 5000;
                        std::map<int, std::wstring> delCmdToRoleName;
                        if (!dbRoles.empty())
                        {
                            std::vector<ContextMenuItem> delSub;
                            for (const auto& r : dbRoles)
                            {
                                int cmdId = delCmdBase++;
                                delCmdToRoleName[cmdId] = r.roleName;
                                std::wstring label = r.roleName + L" (" + r.category + L")";
                                delSub.push_back(ContextMenuItem::Action(cmdId, L"\xE74D", label));
                            }
                            menuItems.push_back(ContextMenuItem::Separator());
                            menuItems.push_back(ContextMenuItem::SubMenu(L"\xE74D", L"Delete Role from DB...", delSub));
                        }

                        menuItems.push_back(ContextMenuItem::Separator());
                        const int ID_ADD_CUSTOM = 9001;
                        const int ID_RESTORE_DEFAULTS = 9002;
                        menuItems.push_back(ContextMenuItem::Action(ID_ADD_CUSTOM, L"\xE710", L"Add New Role to DB..."));
                        menuItems.push_back(ContextMenuItem::Action(ID_RESTORE_DEFAULTS, L"\xE777", L"Restore Default Roles"));

                        RECT rcAnchorScreen = ctrl.rc;
                        MapWindowPoints(hWnd, NULL, (LPPOINT)&rcAnchorScreen, 2);
                        int choice = ModernContextMenu::Show(hWnd, rcAnchorScreen.left, rcAnchorScreen.bottom + 2, menuItems, TRUE, 220, &rcAnchorScreen);
                        if (IsWindow(hWnd))
                        {
                            SetActiveWindow(hWnd);
                            SetForegroundWindow(hWnd);
                        }

                        if (choice >= 1000 && choice < roleCmdBase)
                        {
                            pool.role = cmdToRoleName[choice];
                            pState->isDirtyBlueprint = true;
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                        else if (choice >= 5000 && choice < delCmdBase)
                        {
                            std::wstring delRole = delCmdToRoleName[choice];
                            if (!delRole.empty())
                            {
                                int res = ShowModernMessageBox(hWnd, (L"Are you sure you want to permanently delete role '" + delRole + L"' from the database?\n\nExisting blueprints that reference this role will keep their text, but it will be removed from the selection catalog.").c_str(), L"Delete Blueprint Role", MB_YESNO | MB_ICONWARNING);
                                if (res == IDYES)
                                {
                                    DatabaseManager::DeleteBlueprintRole(delRole);
                                    pState->isDirtyBlueprint = true;
                                    InvalidateRect(hWnd, NULL, FALSE);
                                }
                            }
                        }
                        else if (choice == ID_ADD_CUSTOM)
                        {
                            std::wstring newRole;
                            if (ShowStudioPrompt(hWnd, L"Add Blueprint Role (Role Name)", L"Enter custom role name (e.g. GeneratorCar, InspectionCar, Saloon, BrakeVan):", L"", newRole))
                            {
                                if (!newRole.empty())
                                {
                                    std::replace(newRole.begin(), newRole.end(), L' ', L'_');
                                    std::wstring newCat;
                                    if (ShowStudioPrompt(hWnd, L"Add Blueprint Role (Category)", L"Enter Category Name for this role (e.g. Locomotives & Cabs, Coaches, Freight, Departmental, Special Stock):", L"Custom", newCat))
                                    {
                                        if (newCat.empty()) newCat = L"Custom";
                                        DatabaseManager::AddBlueprintRole(newRole, newCat, false);
                                        pool.role = newRole;
                                        pState->isDirtyBlueprint = true;
                                        InvalidateRect(hWnd, NULL, FALSE);
                                    }
                                }
                            }
                        }
                        else if (choice == ID_RESTORE_DEFAULTS)
                        {
                            DatabaseManager::RestoreDefaultBlueprintRoles();
                            ShowModernMessageBox(hWnd, L"Default blueprint roles restored successfully in the database.", L"Restore Default Roles", MB_OK | MB_ICONINFORMATION);
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_POOL_RENAME:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        std::wstring oldName = pool.poolName;
                        std::wstring newName;
                        if (ShowStudioPrompt(hWnd, L"Rename Pool", L"Enter new pool name:", oldName, newName))
                        {
                            if (!newName.empty() && newName != oldName)
                            {
                                std::replace(newName.begin(), newName.end(), L' ', L'_');
                                pool.poolName = newName;
                                if (p < (int)pState->activeConfig.sequence.size())
                                {
                                    pState->activeConfig.sequence[p] = newName;
                                }
                                if (p < (int)pState->activeBinding.pools.size())
                                {
                                    pState->activeBinding.pools[p].poolName = newName;
                                    pState->isDirtyBindings = true;
                                }
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                    }
                    break;
                }
                case ClickControl::BTN_POOL_CLONE:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto copyPool = pState->activeConfig.pools[p];
                        int cNum = 2;
                        std::wstring base = copyPool.poolName + L"_Copy";
                        std::wstring candidate = base;
                        while (true)
                        {
                            bool exists = false;
                            for (const auto& pool : pState->activeConfig.pools)
                            {
                                if (_wcsicmp(pool.poolName.c_str(), candidate.c_str()) == 0) { exists = true; break; }
                            }
                            if (!exists) break;
                            candidate = base + L"_" + std::to_wstring(cNum++);
                        }
                        copyPool.poolName = candidate;
                        pState->activeConfig.pools.insert(pState->activeConfig.pools.begin() + p + 1, copyPool);
                        pState->activeConfig.sequence.clear();
                        for (const auto& pl : pState->activeConfig.pools) {
                            pState->activeConfig.sequence.push_back(pl.poolName);
                        }

                        if (p < (int)pState->activeBinding.pools.size())
                        {
                            auto copyBnd = pState->activeBinding.pools[p];
                            copyBnd.poolName = candidate;
                            pState->activeBinding.pools.insert(pState->activeBinding.pools.begin() + p + 1, copyBnd);
                            pState->isDirtyBindings = true;
                        }

                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_MIN_DEC:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        if (pool.minCount > 0) pool.minCount--;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_MIN_INC:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        pool.minCount++;
                        if (pool.minCount > pool.maxCount) pool.maxCount = pool.minCount;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_MIN_EDIT:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        std::wstring res;
                        if (ShowStudioPrompt(hWnd, L"Edit Minimum Count", L"Enter minimum vehicle count for pool (numbers only):", std::to_wstring(pool.minCount), res, true, false))
                        {
                            try
                            {
                                int val = std::stoi(res);
                                if (val >= 0)
                                {
                                    pool.minCount = val;
                                    if (pool.minCount > pool.maxCount) pool.maxCount = pool.minCount;
                                    InvalidateRect(hWnd, NULL, FALSE);
                                }
                            }
                            catch (...) {}
                        }
                    }
                    break;
                }
                case ClickControl::BTN_POOL_MAX_DEC:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        if (pool.maxCount > 1 && pool.maxCount > pool.minCount) pool.maxCount--;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_MAX_INC:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        pool.maxCount++;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_MAX_EDIT:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        std::wstring res;
                        if (ShowStudioPrompt(hWnd, L"Edit Maximum Count", L"Enter maximum vehicle count for pool (numbers only):", std::to_wstring(pool.maxCount), res, true, false))
                        {
                            try
                            {
                                int val = std::stoi(res);
                                if (val >= 1)
                                {
                                    pool.maxCount = val;
                                    if (pool.maxCount < pool.minCount) pool.minCount = pool.maxCount;
                                    InvalidateRect(hWnd, NULL, FALSE);
                                }
                            }
                            catch (...) {}
                        }
                    }
                    break;
                }
                case ClickControl::BTN_TOTAL_MIN_DEC:
                {
                    if (pState->activeConfig.minLength > 0)
                    {
                        pState->activeConfig.minLength--;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_TOTAL_MIN_INC:
                {
                    pState->activeConfig.minLength++;
                    if (pState->activeConfig.minLength > pState->activeConfig.maxLength)
                        pState->activeConfig.maxLength = pState->activeConfig.minLength;
                    pState->isDirtyBlueprint = true;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_TOTAL_MIN_EDIT:
                {
                    std::wstring res;
                    if (ShowStudioPrompt(hWnd, L"Edit Total Min Units", L"Enter minimum total train units (numbers only):", std::to_wstring(pState->activeConfig.minLength), res, true, false))
                    {
                        try
                        {
                            int val = std::stoi(res);
                            if (val >= 0)
                            {
                                pState->activeConfig.minLength = val;
                                if (pState->activeConfig.maxLength < pState->activeConfig.minLength)
                                    pState->activeConfig.maxLength = pState->activeConfig.minLength;
                                pState->isDirtyBlueprint = true;
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                        catch (...) {}
                    }
                    break;
                }
                case ClickControl::BTN_TOTAL_MAX_DEC:
                {
                    if (pState->activeConfig.maxLength > 1 && pState->activeConfig.maxLength > pState->activeConfig.minLength)
                    {
                        pState->activeConfig.maxLength--;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_TOTAL_MAX_INC:
                {
                    pState->activeConfig.maxLength++;
                    pState->isDirtyBlueprint = true;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_TOTAL_MAX_EDIT:
                {
                    std::wstring res;
                    if (ShowStudioPrompt(hWnd, L"Edit Total Max Units", L"Enter maximum total train units (numbers only):", std::to_wstring(pState->activeConfig.maxLength), res, true, false))
                    {
                        try
                        {
                            int val = std::stoi(res);
                            if (val >= 1)
                            {
                                pState->activeConfig.maxLength = val;
                                if (pState->activeConfig.minLength > pState->activeConfig.maxLength)
                                    pState->activeConfig.minLength = pState->activeConfig.maxLength;
                                pState->isDirtyBlueprint = true;
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                        catch (...) {}
                    }
                    break;
                }
                case ClickControl::BTN_TOTAL_MODE_FIXED:
                {
                    pState->isFixedUnits = true;
                    if (pState->activeConfig.minLength <= 0) pState->activeConfig.minLength = 12;
                    pState->activeConfig.maxLength = pState->activeConfig.minLength;
                    pState->isDirtyBlueprint = true;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_TOTAL_MODE_VARIABLE:
                {
                    pState->isFixedUnits = false;
                    if (pState->activeConfig.minLength <= 0) pState->activeConfig.minLength = 12;
                    if (pState->activeConfig.maxLength <= pState->activeConfig.minLength)
                    {
                        pState->activeConfig.maxLength = pState->activeConfig.minLength + 2;
                    }
                    pState->isDirtyBlueprint = true;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_TOTAL_FIXED_DEC:
                {
                    if (pState->activeConfig.minLength > 1)
                    {
                        pState->activeConfig.minLength--;
                        pState->activeConfig.maxLength = pState->activeConfig.minLength;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_TOTAL_FIXED_INC:
                {
                    pState->activeConfig.minLength++;
                    pState->activeConfig.maxLength = pState->activeConfig.minLength;
                    pState->isDirtyBlueprint = true;
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_TOTAL_FIXED_EDIT:
                {
                    std::wstring res;
                    if (ShowStudioPrompt(hWnd, L"Edit Fixed Total Units", L"Enter exact total train units (e.g. 16, 20, 22, 24):", std::to_wstring(pState->activeConfig.minLength), res, true, false))
                    {
                        try
                        {
                            int val = std::stoi(res);
                            if (val >= 1)
                            {
                                pState->activeConfig.minLength = val;
                                pState->activeConfig.maxLength = val;
                                pState->isDirtyBlueprint = true;
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                        catch (...) {}
                    }
                    break;
                }
                case ClickControl::BTN_EDIT_NAME:
                {
                    std::wstring val;
                    if (ShowStudioPrompt(hWnd, L"Edit Train Name", L"Enter the display name for this train configuration:", pState->activeConfig.name, val))
                    {
                        pState->activeConfig.name = val;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_EDIT_ID:
                {
                    std::wstring val;
                    if (ShowStudioPrompt(hWnd, L"Edit Train ID", L"Enter the unique Train Identifier (used in activities/consists):", pState->activeConfig.id, val))
                    {
                        pState->activeConfig.id = val;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_EDIT_TYPE:
                {
                    std::wstring val;
                    if (ShowStudioPrompt(hWnd, L"Edit Train Type / Power", L"Enter locomotive / power traction type (e.g. Electric, Diesel, EMU):", pState->activeConfig.trainType, val))
                    {
                        pState->activeConfig.trainType = val;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_EDIT_CATEGORY:
                {
                    std::wstring val;
                    if (ShowStudioPrompt(hWnd, L"Edit Category", L"Enter service category (e.g. Express, Superfast, Freight, Passenger):", pState->activeConfig.category, val))
                    {
                        pState->activeConfig.category = val;
                        pState->selectedCategory = val;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_EDIT_MAXSPEED:
                {
                    std::wstring initVal = (pState->activeConfig.maxSpeedKmph > 0.0) ? std::to_wstring((int)pState->activeConfig.maxSpeedKmph) : L"";
                    std::wstring val;
                    if (ShowStudioPrompt(hWnd, L"Edit Speed Limit", L"Enter maximum speed limit in km/h (numbers only):", initVal, val, true, true))
                    {
                        try {
                            pState->activeConfig.maxSpeedKmph = std::stod(val);
                        } catch (...) {
                            pState->activeConfig.maxSpeedKmph = 0.0;
                        }
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_EDIT_PERFFACTOR:
                {
                    wchar_t buf[32];
                    swprintf_s(buf, L"%.2f", pState->activeConfig.perfFactor);
                    std::wstring initVal = buf;
                    while (initVal.size() > 1 && initVal.find(L'.') != std::wstring::npos && (initVal.back() == L'0' || initVal.back() == L'.')) {
                        if (initVal.back() == L'.') { initVal.pop_back(); break; }
                        initVal.pop_back();
                    }
                    std::wstring val;
                    if (ShowStudioPrompt(hWnd, L"Edit Performance Factor", L"Enter performance factor % (e.g. 1.0 or 0.85):", initVal, val, true, true))
                    {
                        try {
                            double pf = std::stod(val);
                            if (pf > 0.0) pState->activeConfig.perfFactor = pf;
                        } catch (...) {
                            pState->activeConfig.perfFactor = 1.0;
                        }
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_EDIT_DESC:
                {
                    std::wstring val;
                    if (ShowStudioPrompt(hWnd, L"Edit Description", L"Enter train description, rake details or operational notes:", pState->activeConfig.description, val))
                    {
                        pState->activeConfig.description = val;
                        pState->isDirtyBlueprint = true;
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_SAVE_BLUEPRINT:
                {
                    pState->SyncActiveConfigFromFields();

                    if (pState->activeConfig.id.empty())
                    {
                        ShowModernMessageBox(hWnd, L"Please enter a valid unique Train ID before saving.", L"Missing Train ID", MB_OK | MB_ICONWARNING);
                        break;
                    }

                    if (pState->activeConfig.category.empty())
                    {
                        std::wstring newCat;
                        if (ShowStudioPrompt(hWnd, L"Specify Category", L"Enter category folder name (no spaces):", L"", newCat))
                        {
                            pState->activeConfig.category = newCat;
                            pState->selectedCategory = newCat;
                        }
                        else
                        {
                            pState->activeConfig.category = L"Express";
                        }
                    }

                    // Sync sequence with current pools
                    pState->activeConfig.sequence.clear();
                    for (const auto& p : pState->activeConfig.pools)
                    {
                        pState->activeConfig.sequence.push_back(p.poolName);
                    }

                    std::wstring trainFolder = TrainConfigManager::SanitizeFileName(pState->activeConfig.name);
                    if (trainFolder.empty()) trainFolder = TrainConfigManager::SanitizeID(pState->activeConfig.id);
                    std::wstring trainDir = TrainConfigManager::GetTrainConfigsRootDir() + L"\\" + pState->activeConfig.category + L"\\" + trainFolder;
                    try { fs::create_directories(trainDir); } catch (...) {}
                    std::wstring fileName = trainFolder + L".train";
                    std::wstring newFilePath = trainDir + L"\\" + fileName;
                    if (!pState->activeConfig.filePath.empty() && _wcsicmp(pState->activeConfig.filePath.c_str(), newFilePath.c_str()) != 0) { DeleteFileW(pState->activeConfig.filePath.c_str()); }
                    pState->activeConfig.filePath = newFilePath;
                    pState->activeConfig.relativePath = pState->activeConfig.category + L"\\" + trainFolder + L"\\" + fileName;

                    if (TrainConfigManager::SaveTrainConfig(newFilePath, pState->activeConfig))
                    {
                        TrainConfigManager::ScanTrainConfigs();
                        for (size_t i = 0; i < TrainConfigManager::g_LoadedConfigsCache.size(); ++i)
                        {
                            if (TrainConfigManager::g_LoadedConfigsCache[i].id == pState->activeConfig.id)
                            {
                                pState->selectedConfigIdx = (int)i;
                                break;
                            }
                        }
                        ShowModernMessageBox(hWnd, (L"Successfully saved .train blueprint:\n" + newFilePath).c_str(), L"Blueprint Saved", MB_OK | MB_ICONINFORMATION);
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    else
                    {
                        ShowModernMessageBox(hWnd, (L"Failed to write .train file:\n" + newFilePath).c_str(), L"Save Error", MB_OK | MB_ICONERROR);
                    }
                    break;
                }
                case ClickControl::BTN_SWITCH_TO_BINDINGS:
                {
                    pState->SwitchToTab(1);
                    break;
                }
                case ClickControl::BTN_POOL_UP:
                {
                    int p = ctrl.index;
                    if (p > 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        std::swap(pState->activeConfig.pools[p], pState->activeConfig.pools[p - 1]);
                        if (p < (int)pState->activeBinding.pools.size())
                        {
                            std::swap(pState->activeBinding.pools[p], pState->activeBinding.pools[p - 1]);
                            pState->isDirtyBindings = true;
                        }
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_DOWN:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p + 1 < (int)pState->activeConfig.pools.size())
                    {
                        std::swap(pState->activeConfig.pools[p], pState->activeConfig.pools[p + 1]);
                        if (p + 1 < (int)pState->activeBinding.pools.size())
                        {
                            std::swap(pState->activeBinding.pools[p], pState->activeBinding.pools[p + 1]);
                            pState->isDirtyBindings = true;
                        }
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_DELETE:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        pState->activeConfig.pools.erase(pState->activeConfig.pools.begin() + p);
                        if (p < (int)pState->activeBinding.pools.size())
                        {
                            pState->activeBinding.pools.erase(pState->activeBinding.pools.begin() + p);
                            pState->isDirtyBindings = true;
                        }
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_POOL_EDIT:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        auto& pool = pState->activeConfig.pools[p];
                        std::wstring newTags;
                        if (ShowStudioPrompt(hWnd, L"Edit Filter Tags (" + pool.poolName + L")", L"Enter comma-separated matching tags / keywords:", pool.filterTag, newTags))
                        {
                            pool.filterTag = newTags;
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_POOL_CLEAR_TAGS:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        pState->activeConfig.pools[p].filterTag.clear();
                        if (!pState->activeConfig.filePath.empty())
                        {
                            TrainConfigManager::SaveTrainConfig(pState->activeConfig.filePath, pState->activeConfig);
                        }
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_BIND_TOGGLE_MATCH_UNTAGGED:
                {
                    pState->matchUntaggedByName = !pState->matchUntaggedByName;
                    SetTimer(hWnd, 9003, 16, NULL);
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_BIND_SMART_MATCH:
                {
                    int added = AutoPopulateBlueprintBindings(pState->activeConfig, pState->activeBinding, pState->matchUntaggedByName);
                    pState->activeBinding.trainID = pState->activeConfig.id;
                    pState->activeBinding.configName = pState->activeConfig.name;
                    TrainConfigManager::SaveTrainBinding(pState->activeConfig, pState->activeBinding);
                    pState->isDirtyBindings = false;
                    ShowModernMessageBox(hWnd, (L"Smart Match successfully allocated " + std::to_wstring(added) + L" matching rolling stock units across all pools!").c_str(), L"Smart Library Match", MB_OK | MB_ICONINFORMATION);
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_BIND_SAVE:
                {
                    pState->activeBinding.trainID = pState->activeConfig.id;
                    pState->activeBinding.configName = pState->activeConfig.name;
                    if (TrainConfigManager::SaveTrainBinding(pState->activeConfig, pState->activeBinding))
                    {
                        std::wstring p = TrainConfigManager::GetBindingFilePathForConfig(pState->activeConfig);
                        ShowModernMessageBox(hWnd, (L"Successfully saved local rolling stock bindings:\n" + p).c_str(), L"Bindings Saved", MB_OK | MB_ICONINFORMATION);
                    }
                    InvalidateRect(hWnd, NULL, FALSE);
                    break;
                }
                case ClickControl::BTN_BIND_OPEN_FOLDER:
                {
                    std::wstring dir = TrainConfigManager::GetTrainConfigsRootDir();
                    if (!pState->activeConfig.filePath.empty())
                    {
                        try {
                            fs::path p(pState->activeConfig.filePath);
                            if (fs::exists(p.parent_path())) dir = p.parent_path().wstring();
                        } catch (...) {}
                    }
                    else if (!pState->selectedCategory.empty())
                    {
                        std::wstring sub = dir + L"\\" + pState->selectedCategory;
                        if (fs::exists(sub)) dir = sub;
                    }
                    ShellExecuteW(NULL, L"open", dir.c_str(), NULL, NULL, SW_SHOWNORMAL);
                    break;
                }
                case ClickControl::BTN_BIND_POOL_COLLAPSE_TOGGLE:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        if (pState->collapsedBindingPools.count(p))
                            pState->collapsedBindingPools.erase(p);
                        else
                            pState->collapsedBindingPools.insert(p);
                        InvalidateRect(hWnd, NULL, FALSE);
                    }
                    break;
                }
                case ClickControl::BTN_BIND_POOL_MODE_TOGGLE:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        const auto& pool = pState->activeConfig.pools[p];
                        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                        if (pBP)
                        {
                            pBP->pickMode = (pBP->pickMode == PoolManager::PoolPickMode::Random) ?
                                            PoolManager::PoolPickMode::Sequential :
                                            PoolManager::PoolPickMode::Random;
                            pState->isDirtyBindings = true;
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_BIND_POOL_FLIP_TOGGLE:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        const auto& pool = pState->activeConfig.pools[p];
                        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                        if (pBP)
                        {
                            if (pBP->flipPolicy == PoolManager::PoolFlipPolicy::ForwardOnly)
                                pBP->flipPolicy = PoolManager::PoolFlipPolicy::AllowRandom;
                            else if (pBP->flipPolicy == PoolManager::PoolFlipPolicy::AllowRandom)
                                pBP->flipPolicy = PoolManager::PoolFlipPolicy::AlwaysFlipped;
                            else
                                pBP->flipPolicy = PoolManager::PoolFlipPolicy::ForwardOnly;

                            pState->isDirtyBindings = true;
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_BIND_POOL_COPY_UNITS:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        const auto& pool = pState->activeConfig.pools[p];
                        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                        if (pBP && !pBP->units.empty())
                        {
                            std::vector<ConsistReader::UnitInfo> clipUnits;
                            for (const auto& pu : pBP->units)
                            {
                                ConsistReader::UnitInfo ui;
                                ui.uid = pu.szFileName;
                                ui.parentDir = pu.szFolder;
                                ui.isEngine = pu.isEngine;
                                ui.isFlipped = (pu.flipMode == PoolManager::UnitFlipMode::Flipped);
                                clipUnits.push_back(ui);
                            }
                            SetAppClipboardUnits(clipUnits);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_BIND_POOL_PASTE_UNITS:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        const auto& pool = pState->activeConfig.pools[p];
                        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                        const auto& clipUnits = GetAppClipboardUnits();
                        if (pBP && !clipUnits.empty())
                        {
                            int added = 0;
                            for (const auto& u : clipUnits)
                            {
                                bool exists = false;
                                for (const auto& eu : pBP->units)
                                {
                                    if (_wcsicmp(eu.szFileName.c_str(), u.uid.c_str()) == 0 &&
                                        _wcsicmp(eu.szFolder.c_str(), u.parentDir.c_str()) == 0)
                                    {
                                        exists = true;
                                        break;
                                    }
                                }
                                if (!exists)
                                {
                                    PoolManager::PoolUnit pu;
                                    pu.szFileName = u.uid;
                                    pu.szFolder = u.parentDir;
                                    pu.isEngine = u.isEngine;
                                    pu.flipMode = u.isFlipped ? PoolManager::UnitFlipMode::Flipped : PoolManager::UnitFlipMode::Auto;
                                    pBP->units.push_back(pu);
                                    added++;
                                }
                            }
                            if (added > 0)
                            {
                                pState->isDirtyBindings = true;
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                    }
                    break;
                }
                case ClickControl::BTN_BIND_POOL_CLEAR_UNITS:
                {
                    int p = ctrl.index;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        const auto& pool = pState->activeConfig.pools[p];
                        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                        if (pBP && !pBP->units.empty())
                        {
                            int res = ShowModernMessageBox(hWnd, (L"Are you sure you want to clear all " + std::to_wstring(pBP->units.size()) + L" allocated units from pool '" + pool.poolName + L"'?").c_str(), L"Clear Pool Units", MB_YESNO | MB_ICONWARNING);
                            if (res == IDYES)
                            {
                                pBP->units.clear();
                                pState->isDirtyBindings = true;
                                InvalidateRect(hWnd, NULL, FALSE);
                            }
                        }
                    }
                    break;
                }
                case ClickControl::BTN_UNIT_REMOVE:
                {
                    int p = ctrl.index;
                    int u = ctrl.subIndex;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        const auto& pool = pState->activeConfig.pools[p];
                        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                        if (pBP && u >= 0 && u < (int)pBP->units.size())
                        {
                            pBP->units.erase(pBP->units.begin() + u);
                            pState->isDirtyBindings = true;
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                case ClickControl::BTN_UNIT_FLIP_TOGGLE:
                {
                    int p = ctrl.index;
                    int u = ctrl.subIndex;
                    if (p >= 0 && p < (int)pState->activeConfig.pools.size())
                    {
                        const auto& pool = pState->activeConfig.pools[p];
                        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, p, pool.poolName);
                        if (pBP && u >= 0 && u < (int)pBP->units.size())
                        {
                            auto& pu = pBP->units[u];
                            if (pu.flipMode == PoolManager::UnitFlipMode::Auto)
                                pu.flipMode = PoolManager::UnitFlipMode::Forward;
                            else if (pu.flipMode == PoolManager::UnitFlipMode::Forward)
                                pu.flipMode = PoolManager::UnitFlipMode::Flipped;
                            else if (pu.flipMode == PoolManager::UnitFlipMode::Flipped)
                                pu.flipMode = PoolManager::UnitFlipMode::Random;
                            else
                                pu.flipMode = PoolManager::UnitFlipMode::Auto;

                            pState->isDirtyBindings = true;
                            InvalidateRect(hWnd, NULL, FALSE);
                        }
                    }
                    break;
                }
                default:
                    break;
                }
            }
        }
        pState->pressedControlIdx = -1;
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    }

    case WM_LBUTTONDBLCLK:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (pt.x < pState->sidebarWidth)
        {
            for (const auto& item : pState->treeItems)
            {
                if (item.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER && PtInRect(&item.rcRow, pt))
                {
                    if (pState->collapsedCategories.count(item.category) > 0)
                        pState->collapsedCategories.erase(item.category);
                    else
                        pState->collapsedCategories.insert(item.category);
                    InvalidateRect(hWnd, NULL, FALSE);
                    return 0;
                }
            }
        }
        break;
    }

    case WM_RBUTTONUP:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        int topY = 66 + 46;
        if (pt.x < pState->sidebarWidth && pt.y > topY)
        {
            int hitIdx = -1;
            for (size_t i = 0; i < pState->treeItems.size(); ++i)
            {
                if (PtInRect(&pState->treeItems[i].rcRow, pt))
                {
                    hitIdx = (int)i;
                    break;
                }
            }

            POINT ptScreen = pt;
            ClientToScreen(hWnd, &ptScreen);

            if (hitIdx >= 0)
            {
                const auto& item = pState->treeItems[hitIdx];
                if (item.type == StudioDlgState::TreeExplorerItem::ITEM_TRAIN)
                {
                    pState->SyncActiveConfigFromFields();
                    pState->selectedConfigIdx = item.configIndex;
                    pState->activeConfig = TrainConfigManager::g_LoadedConfigsCache[item.configIndex];
                    SyncBlueprintEditsFromConfig(pState);
                    pState->selectedCategory = pState->activeConfig.category;
                    TrainConfigManager::LoadTrainBinding(pState->activeConfig, pState->activeBinding);
                    pState->PopulateFieldsFromActiveConfig();
                    InvalidateRect(hWnd, NULL, FALSE);

                    std::vector<ContextMenuItem> mItems;
                    mItems.push_back(ContextMenuItem::Action(101, L"\xE8C8", L"Duplicate / Clone"));
                    mItems.push_back(ContextMenuItem::Separator());
                    mItems.push_back(ContextMenuItem::Action(102, L"\xE8C6", L"Cut", L"Ctrl+X"));
                    mItems.push_back(ContextMenuItem::Action(103, L"\xE8C8", L"Copy", L"Ctrl+C"));
                    mItems.push_back(ContextMenuItem::Action(104, L"\xE70F", L"Rename...", L"F2"));
                    mItems.push_back(ContextMenuItem::Separator());
                    mItems.push_back(ContextMenuItem::Action(105, L"\xE74D", L"Delete...", L"Del"));
                    mItems.push_back(ContextMenuItem::Separator());
                    mItems.push_back(ContextMenuItem::Action(106, L"\xE838", L"Reveal on Disk"));

                    int cmd = ModernContextMenu::Show(hWnd, ptScreen.x, ptScreen.y, mItems, TRUE, 220);
                    if (IsWindow(hWnd)) { SetActiveWindow(hWnd); SetForegroundWindow(hWnd); }
                    HandleTreeContextMenuCmd(hWnd, pState, cmd, hitIdx);
                    return 0;
                }
                else if (item.type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER)
                {
                    pState->selectedCategory = item.category;
                    pState->selectedConfigIdx = -1;
                    InvalidateRect(hWnd, NULL, FALSE);

                    std::vector<ContextMenuItem> mItems;
                    mItems.push_back(ContextMenuItem::Action(201, L"\xE710", L"New Train Here..."));
                    mItems.push_back(ContextMenuItem::Action(202, L"\xE8F4", L"New Subfolder..."));
                    mItems.push_back(ContextMenuItem::Separator());
                    mItems.push_back(ContextMenuItem::Action(203, L"\xE8C6", L"Cut Folder", L"Ctrl+X"));
                    mItems.push_back(ContextMenuItem::Action(204, L"\xE8C8", L"Copy Folder", L"Ctrl+C"));
                    bool canPaste = (pState->clipboardOp != StudioDlgState::CLIP_NONE && !pState->clipSourcePath.empty());
                    mItems.push_back(ContextMenuItem::Action(205, L"\xE77F", L"Paste", L"Ctrl+V", canPaste));
                    mItems.push_back(ContextMenuItem::Separator());
                    mItems.push_back(ContextMenuItem::Action(206, L"\xE70F", L"Rename Folder...", L"F2"));
                    mItems.push_back(ContextMenuItem::Action(207, L"\xE74D", L"Delete Folder...", L"Del"));
                    mItems.push_back(ContextMenuItem::Separator());
                    mItems.push_back(ContextMenuItem::Action(208, L"\xE838", L"Open in Windows Explorer"));

                    int cmd = ModernContextMenu::Show(hWnd, ptScreen.x, ptScreen.y, mItems, TRUE, 220);
                    if (IsWindow(hWnd)) { SetActiveWindow(hWnd); SetForegroundWindow(hWnd); }
                    HandleTreeContextMenuCmd(hWnd, pState, cmd, hitIdx);
                    return 0;
                }
            }
            else
            {
                std::vector<ContextMenuItem> mItems;
                mItems.push_back(ContextMenuItem::Action(301, L"\xE710", L"New Train Blueprint..."));
                mItems.push_back(ContextMenuItem::Action(302, L"\xE8F4", L"New Folder..."));
                bool canPaste = (pState->clipboardOp != StudioDlgState::CLIP_NONE && !pState->clipSourcePath.empty());
                mItems.push_back(ContextMenuItem::Action(303, L"\xE77F", L"Paste", L"Ctrl+V", canPaste));
                mItems.push_back(ContextMenuItem::Separator());
                mItems.push_back(ContextMenuItem::Action(304, L"\xE8D5", L"Expand All"));
                mItems.push_back(ContextMenuItem::Action(305, L"\xE8D5", L"Collapse All"));
                mItems.push_back(ContextMenuItem::Action(306, L"\xE72C", L"Rescan from Disk"));
                mItems.push_back(ContextMenuItem::Action(307, L"\xE838", L"Open TrainConfigs Folder"));

                int cmd = ModernContextMenu::Show(hWnd, ptScreen.x, ptScreen.y, mItems, TRUE, 220);
                if (IsWindow(hWnd)) { SetActiveWindow(hWnd); SetForegroundWindow(hWnd); }
                HandleTreeContextMenuCmd(hWnd, pState, cmd, -1);
                return 0;
            }
        }
        break;
    }

    case WM_KEYDOWN:
    {
        bool isCtrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (wParam == VK_F2)
        {
            if (pState->selectedConfigIdx >= 0)
                HandleTreeContextMenuCmd(hWnd, pState, 104, -1);
            else if (!pState->selectedCategory.empty())
            {
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    if (pState->treeItems[i].type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER && pState->treeItems[i].category == pState->selectedCategory)
                    {
                        HandleTreeContextMenuCmd(hWnd, pState, 206, (int)i);
                        break;
                    }
                }
            }
            return 0;
        }
        else if (wParam == VK_DELETE)
        {
            if (pState->selectedConfigIdx >= 0)
                HandleTreeContextMenuCmd(hWnd, pState, 105, -1);
            else if (!pState->selectedCategory.empty())
            {
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    if (pState->treeItems[i].type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER && pState->treeItems[i].category == pState->selectedCategory)
                    {
                        HandleTreeContextMenuCmd(hWnd, pState, 207, (int)i);
                        break;
                    }
                }
            }
            return 0;
        }
        else if (isCtrl && (wParam == 'C' || wParam == 'c'))
        {
            if (pState->selectedConfigIdx >= 0)
            {
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    if (pState->treeItems[i].type == StudioDlgState::TreeExplorerItem::ITEM_TRAIN && pState->treeItems[i].configIndex == pState->selectedConfigIdx)
                    {
                        HandleTreeContextMenuCmd(hWnd, pState, 103, (int)i);
                        break;
                    }
                }
            }
            else if (!pState->selectedCategory.empty())
            {
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    if (pState->treeItems[i].type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER && pState->treeItems[i].category == pState->selectedCategory)
                    {
                        HandleTreeContextMenuCmd(hWnd, pState, 204, (int)i);
                        break;
                    }
                }
            }
            return 0;
        }
        else if (isCtrl && (wParam == 'X' || wParam == 'x'))
        {
            if (pState->selectedConfigIdx >= 0)
            {
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    if (pState->treeItems[i].type == StudioDlgState::TreeExplorerItem::ITEM_TRAIN && pState->treeItems[i].configIndex == pState->selectedConfigIdx)
                    {
                        HandleTreeContextMenuCmd(hWnd, pState, 102, (int)i);
                        break;
                    }
                }
            }
            else if (!pState->selectedCategory.empty())
            {
                for (size_t i = 0; i < pState->treeItems.size(); ++i)
                {
                    if (pState->treeItems[i].type == StudioDlgState::TreeExplorerItem::ITEM_FOLDER && pState->treeItems[i].category == pState->selectedCategory)
                    {
                        HandleTreeContextMenuCmd(hWnd, pState, 203, (int)i);
                        break;
                    }
                }
            }
            return 0;
        }
        else if (isCtrl && (wParam == 'V' || wParam == 'v'))
        {
            ExecuteTreePaste(hWnd, pState, pState->selectedCategory);
            return 0;
        }
        break;
    }

    case WM_TITLEBAR_TABCHANGED:
    {
        if (pState)
        {
            int tabIndex = (int)wParam;
            pState->SwitchToTab(tabIndex);
        }
        return 0;
    }

    case WM_COMMAND:
    {
        WORD wmEvent = HIWORD(wParam);
        HWND hwndCtrl = (HWND)lParam;
        if (wmEvent == EN_CHANGE && hwndCtrl && pState && !pState->isSyncingBpEdits)
        {
            pState->isDirtyBlueprint = true;
            wchar_t buf[512] = { 0 };
            if (hwndCtrl == pState->hEditBpName)
            {
                GetWindowTextW(pState->hEditBpName, buf, 512);
                pState->activeConfig.name = buf;
            }
            else if (hwndCtrl == pState->hEditBpId)
            {
                GetWindowTextW(pState->hEditBpId, buf, 512);
                pState->activeConfig.id = buf;
            }
            else if (hwndCtrl == pState->hEditBpType)
            {
                GetWindowTextW(pState->hEditBpType, buf, 512);
                pState->activeConfig.trainType = buf;
            }
            else if (hwndCtrl == pState->hEditBpCategory)
            {
                GetWindowTextW(pState->hEditBpCategory, buf, 512);
                pState->activeConfig.category = buf;
                pState->selectedCategory = buf;
            }
            else if (hwndCtrl == pState->hEditBpSpeed)
            {
                GetWindowTextW(pState->hEditBpSpeed, buf, 512);
                try { pState->activeConfig.maxSpeedKmph = std::stod(buf); } catch (...) { pState->activeConfig.maxSpeedKmph = 0.0; }
            }
            else if (hwndCtrl == pState->hEditBpPerf)
            {
                GetWindowTextW(pState->hEditBpPerf, buf, 512);
                try { double pf = std::stod(buf); if (pf > 0.0) pState->activeConfig.perfFactor = pf; } catch (...) { pState->activeConfig.perfFactor = 1.0; }
            }
            else if (hwndCtrl == pState->hEditBpDesc)
            {
                GetWindowTextW(pState->hEditBpDesc, buf, 512);
                pState->activeConfig.description = buf;
            }
        }

        // Custom TitleBar Navigation Commands (Fallback)
        if (LOWORD(wParam) == 30001)
        {
            int tabIndex = (int)lParam;
            if (pState) pState->SwitchToTab(tabIndex);
            return 0;
        }

        // TitleBar Close / Minimize
        if (LOWORD(wParam) == 30002)
        {
            DestroyWindow(hWnd);
            return 0;
        }
        if (LOWORD(wParam) == 30003)
        {
            ShowWindow(hWnd, SW_MINIMIZE);
            return 0;
        }
        if (LOWORD(wParam) == 30004)
        {
            if (IsZoomed(hWnd)) ShowWindow(hWnd, SW_RESTORE);
            else ShowWindow(hWnd, SW_MAXIMIZE);
            return 0;
        }
        break;
    }

    case WM_MOUSEWHEEL:
    {
        if (pState)
        {
            short delta = (short)GET_WHEEL_DELTA_WPARAM(wParam);
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ScreenToClient(hWnd, &pt);

            if (pt.x < pState->sidebarWidth)
            {
                pState->m_sidebarScroll.OnMouseWheel(delta, 48, hWnd);
                pState->sidebarScrollY = pState->m_sidebarScroll.GetPos();
            }
            else
            {
                if (pState->activeTab == 0)
                {
                    if (PtInRect(&pState->rcPoolsBoxLast, pt) && pState->m_editorScroll.IsVisible())
                    {
                        pState->m_editorScroll.OnMouseWheel(delta, 48, hWnd);
                        pState->editorScrollY = pState->m_editorScroll.GetPos();
                    }
                    else
                    {
                        pState->m_pageScroll.OnMouseWheel(delta, 48, hWnd);
                        pState->pageScrollY = pState->m_pageScroll.GetPos();
                    }
                }
                else
                {
                    pState->m_bindingsScroll.OnMouseWheel(delta, 48, hWnd);
                    pState->bindingsScrollY = pState->m_bindingsScroll.GetPos();
                }
            }

            InvalidateRect(hWnd, NULL, FALSE);
            return 0;
        }
        break;
    }

    case WM_DESTROY:
    {
        if (pState)
        {
            if (pState->hFontTitle) DeleteObject(pState->hFontTitle);
            if (pState->hFontMain) DeleteObject(pState->hFontMain);
            if (pState->hFontBold) DeleteObject(pState->hFontBold);
            if (pState->hFontSmall) DeleteObject(pState->hFontSmall);
            if (pState->hFontBadge) DeleteObject(pState->hFontBadge);
            if (pState->hFontIcon) DeleteObject(pState->hFontIcon);
            if (pState->hFontIconSmall) DeleteObject(pState->hFontIconSmall);

            delete pState;
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
        }
        g_hTrainConfigStudioDlg = NULL;
        HWND hOwner = GetWindow(hWnd, GW_OWNER);
        if (hOwner && IsWindow(hOwner) && IsWindowVisible(hOwner))
        {
            SetForegroundWindow(hOwner);
        }
        return 0;
    }

    default:
        break;
    }

    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

// ------------------------------------------------------------------------------------------------
// Public Dialog Launcher
// ------------------------------------------------------------------------------------------------

void ShowTrainConfigStudioDialog(HWND hWndParent, int initialTab)
{
    if (g_hTrainConfigStudioDlg && IsWindow(g_hTrainConfigStudioDlg))
    {
        SetForegroundWindow(g_hTrainConfigStudioDlg);
        return;
    }

    static bool s_Registered = false;
    const wchar_t* szClassName = L"TrainConfigStudioWindowClass";

    if (!s_Registered)
    {
        WNDCLASSEXW wcex = { 0 };
        wcex.cbSize = sizeof(WNDCLASSEXW);
        wcex.style = CS_DBLCLKS;
        wcex.lpfnWndProc = TrainConfigStudioWndProc;
        wcex.hInstance = GetModuleHandleW(NULL);
        wcex.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(107 /* IDI_TRAINSIMCONSISTBUILDER */));
        wcex.hIconSm = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(107), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
        if (!wcex.hIconSm) wcex.hIconSm = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(108 /* IDI_SMALL */));
        wcex.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wcex.hbrBackground = NULL;
        wcex.lpszClassName = szClassName;
        RegisterClassExW(&wcex);
        s_Registered = true;
    }

    StudioDlgState* pState = new StudioDlgState();
    pState->hParent = hWndParent;
    pState->activeTab = initialTab;

    int dlgW = 1140;
    int dlgH = 780;

    RECT rcParent;
    if (hWndParent && IsWindow(hWndParent))
    {
        GetWindowRect(hWndParent, &rcParent);
    }
    else
    {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcParent, 0);
    }

    int x = rcParent.left + (rcParent.right - rcParent.left - dlgW) / 2;
    int y = rcParent.top + (rcParent.bottom - rcParent.top - dlgH) / 2;

    HWND hDlg = CreateWindowExW(
        0, szClassName, L"Train Config Studio",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        x, y, dlgW, dlgH,
        hWndParent, NULL, GetModuleHandleW(NULL), pState
    );

    if (!hDlg)
    {
        delete pState;
        return;
    }

    HICON hIconBig = (HICON)GetClassLongPtrW(hDlg, GCLP_HICON);
    HICON hIconSm = (HICON)GetClassLongPtrW(hDlg, GCLP_HICONSM);
    if (hIconBig) SendMessageW(hDlg, WM_SETICON, ICON_BIG, (LPARAM)hIconBig);
    if (hIconSm)  SendMessageW(hDlg, WM_SETICON, ICON_SMALL, (LPARAM)hIconSm);

    g_hTrainConfigStudioDlg = hDlg;

    BOOL bDark = TRUE;
    DwmSetWindowAttribute(hDlg, DWMWA_USE_IMMERSIVE_DARK_MODE, &bDark, sizeof(bDark));
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_ROUND;
    DwmSetWindowAttribute(hDlg, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));

#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
    COLORREF borderColor = PoolTheme::BorderLine;
    DwmSetWindowAttribute(hDlg, (DWMWINDOWATTRIBUTE)DWMWA_BORDER_COLOR, &borderColor, sizeof(borderColor));

    MARGINS margins = { 0, 0, 0, 0 };
    DwmExtendFrameIntoClientArea(hDlg, &margins);

    SetWindowPos(hDlg, NULL, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

    ShowWindow(hDlg, SW_SHOW);

    RECT rc;
    GetClientRect(hDlg, &rc);
    int clientW = rc.right - rc.left;
    if (pState->hTitleBar && IsWindow(pState->hTitleBar))
    {
        SetWindowPos(pState->hTitleBar, NULL, 0, 0, clientW, 66, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        RedrawWindow(pState->hTitleBar, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    }

    RedrawWindow(hDlg, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
}

// ------------------------------------------------------------------------------------------------
// Drag & Drop Handlers
// ------------------------------------------------------------------------------------------------

bool TrainConfigStudio_IsActive()
{
    return (g_hTrainConfigStudioDlg && IsWindow(g_hTrainConfigStudioDlg) && IsWindowVisible(g_hTrainConfigStudioDlg));
}

HWND TrainConfigStudio_GetHWND()
{
    return g_hTrainConfigStudioDlg;
}

bool TrainConfigStudio_HandleDragHover(POINT ptScreen)
{
    if (!TrainConfigStudio_IsActive()) return false;

    StudioDlgState* pState = (StudioDlgState*)GetWindowLongPtrW(g_hTrainConfigStudioDlg, GWLP_USERDATA);
    if (!pState || pState->activeTab != 1) return false;

    POINT ptClient = ptScreen;
    ScreenToClient(g_hTrainConfigStudioDlg, &ptClient);

    RECT rcClient;
    GetClientRect(g_hTrainConfigStudioDlg, &rcClient);

    // Auto-scroll check for bindings view
    int autoDelta = 0;
    if (pState->m_bindingsScroll.CheckAutoScroll(ptClient, 32, 16, autoDelta))
    {
        int maxScroll = (std::max<int>)(0, pState->totalBindingsH - ((int)rcClient.bottom - 112));
        int newScroll = std::clamp(pState->bindingsScrollY + autoDelta, 0, maxScroll);
        if (newScroll != pState->bindingsScrollY)
        {
            pState->bindingsScrollY = newScroll;
            pState->m_bindingsScroll.SetPos(newScroll);
            InvalidateRect(g_hTrainConfigStudioDlg, NULL, FALSE);
            UpdateWindow(g_hTrainConfigStudioDlg);
        }
    }

    int hitPool = -1;
    for (const auto& hit : pState->bindingPoolCardHits)
    {
        if (PtInRect(&hit.rcCard, ptClient))
        {
            hitPool = hit.poolIdx;
            break;
        }
    }

    if (hitPool != pState->dragHoverPoolIdx)
    {
        pState->dragHoverPoolIdx = hitPool;
        InvalidateRect(g_hTrainConfigStudioDlg, NULL, FALSE);
    }

    if (hitPool != -1 && hitPool >= 0 && hitPool < (int)pState->activeConfig.pools.size())
    {
        std::wstring pName = pState->activeConfig.pools[hitPool].poolName;
        FluentDragGhost::Move(ptScreen, true, L"Add to Pool: " + pName);
        return true;
    }

    return false;
}

bool TrainConfigStudio_HandleDragDrop(POINT ptScreen, const std::vector<ConsistReader::UnitInfo>& units)
{
    if (!TrainConfigStudio_IsActive()) return false;

    StudioDlgState* pState = (StudioDlgState*)GetWindowLongPtrW(g_hTrainConfigStudioDlg, GWLP_USERDATA);
    if (!pState || pState->activeTab != 1) return false;

    POINT ptClient = ptScreen;
    ScreenToClient(g_hTrainConfigStudioDlg, &ptClient);

    int hitPool = -1;
    for (const auto& hit : pState->bindingPoolCardHits)
    {
        if (PtInRect(&hit.rcCard, ptClient))
        {
            hitPool = hit.poolIdx;
            break;
        }
    }

    pState->dragHoverPoolIdx = -1;

    if (hitPool >= 0 && hitPool < (int)pState->activeConfig.pools.size())
    {
        const auto& pool = pState->activeConfig.pools[hitPool];
        TrainConfigManager::TrainBindingPool* pBP = GetBindingPoolByIndex(pState->activeBinding, hitPool, pool.poolName);
        if (pBP)
        {
            for (const auto& u : units)
            {
                bool exists = false;
                for (const auto& eu : pBP->units)
                {
                    if (_wcsicmp(eu.szFileName.c_str(), u.uid.c_str()) == 0 &&
                        _wcsicmp(eu.szFolder.c_str(), u.parentDir.c_str()) == 0)
                    {
                        exists = true;
                        break;
                    }
                }

                if (!exists)
                {
                    PoolManager::PoolUnit pu;
                    pu.szFileName = u.uid;
                    pu.szFolder = u.parentDir;
                    pu.isEngine = u.isEngine;
                    pu.flipMode = u.isFlipped ? PoolManager::UnitFlipMode::Flipped : PoolManager::UnitFlipMode::Auto;
                    pBP->units.push_back(pu);
                }
            }
            pState->isDirtyBindings = true;
            InvalidateRect(g_hTrainConfigStudioDlg, NULL, FALSE);
            return true;
        }
    }

    InvalidateRect(g_hTrainConfigStudioDlg, NULL, FALSE);
    return false;
}
