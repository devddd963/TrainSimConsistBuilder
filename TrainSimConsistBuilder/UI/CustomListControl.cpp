#include "FluentDragGhost.h"
#include "UITheme.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "CustomListControl.h"
#include <windowsx.h>
#include <uxtheme.h>
#include <cmath>
#include <algorithm>
#include <shlwapi.h>

#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "msimg32.lib")

extern HFONT hUIFont;

// Simple theme definition copies
namespace CustomUITheme {
    const COLORREF DarkBackground       = RGB(16, 16, 16);
    const COLORREF DarkHeaderBackground = RGB(33, 33, 33);
    const COLORREF TextPrimary          = RGB(240, 240, 240);
    const COLORREF TextSecondary        = RGB(160, 160, 160);
}

// ---------------------------------------------------------------------------
// Constructor / Destructor
// ---------------------------------------------------------------------------
CustomListControl::CustomListControl()
    : m_hWnd(NULL),
      m_vScroll(ScrollBarOrientation::Vertical),
      m_hScroll(ScrollBarOrientation::Horizontal),
      m_isVirtual(false), m_itemCount(0), m_callback(NULL), m_callbackParam(NULL),
      m_rowBgCallback(NULL), m_rowBgCallbackParam(NULL),
      m_drawCellCallback(NULL), m_drawCellCallbackParam(NULL),
      m_isCellInteractiveCallback(NULL), m_isCellInteractiveCallbackParam(NULL),
      m_bShowVerticalDividers(true),
      m_scrollX(0), m_scrollY(0), m_rowHeight(22), m_headerHeight(28), m_selectedIndex(-1),
      m_isMultiSelect(false), m_anchorRow(-1), m_isMarqueeSelecting(false),
      m_hoveredRow(-1), m_hoveredCol(-1), m_pressedRow(-1), m_pressedCol(-1),
      m_isResizing(false), m_resizeColIndex(-1), m_resizeStartX(0), m_resizeStartWidth(0),
      m_sortColIndex(-1), m_sortAscending(true),
      m_hoverHeaderColIndex(-1), m_pressedHeaderColIndex(-1),
      m_hoverHeaderInDropdown(false), m_pressedHeaderInDropdown(false),
      m_bShowSelectionGutter(false), m_bHoverGutterHeader(false), m_bPressedGutterHeader(false),
      m_hasFocus(false),
    m_typeAheadBuffer(L""),
    m_lastTypeAheadTime(0),
    m_marqueeStartScrollY(0),
    m_marqueeStartScrollX(0),
    m_marqueeCurrentX(0),
    m_marqueeCurrentY(0),
    m_isAutoScrolling(false),
    m_bPotentialDrag(false),
    m_bPotentialItemDrag(false),
    m_bIsItemDragging(false),
    m_dragGhostType(GhostItemType::VehicleUnit),
    m_dropTargetIndex(-1),
    m_bAllowRearrange(false),
    m_bAllowTransferSource(false),
    m_bAllowMarquee(false),
    m_bDrawCardBorder(false),
    m_pendingClickedRow(-1),
    m_bPendingCtrl(false),
    m_bPendingShift(false),
    m_bExplorerJumpNavigation(false),
    m_inlineCopyCol(-1),
    m_copiedRow(-1),
    m_copiedCol(-1),
    m_copiedTick(0),
    m_bHoverCopyBtn(false),
    m_hFontCopyIcon(NULL),
    m_bAutoFitPrimary(false),
    m_bAutoFitLastColumn(true)
{
    m_ptDragStart = { 0, 0 };
    m_ptMarqueeStart = { 0, 0 };
    m_rcMarquee = { 0, 0, 0, 0 };


    m_vScroll.SetOrientation(ScrollBarOrientation::Vertical);
    m_hScroll.SetOrientation(ScrollBarOrientation::Horizontal);
    m_vScroll.SetGutterColor(CustomUITheme::DarkBackground);
    m_hScroll.SetGutterColor(CustomUITheme::DarkBackground);
}

CustomListControl::~CustomListControl()
{

    if (m_hFontCopyIcon) { DeleteObject(m_hFontCopyIcon); m_hFontCopyIcon = NULL; }
}

// ---------------------------------------------------------------------------
// Registration & Creation
// ---------------------------------------------------------------------------
bool CustomListControl::Register(HINSTANCE hInstance)
{
    WNDCLASSEXW wcx = { 0 };
    wcx.cbSize        = sizeof(wcx);
    wcx.style         = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS | CS_GLOBALCLASS;
    wcx.lpfnWndProc   = CustomListControl::WndProc;
    wcx.cbWndExtra    = sizeof(CustomListControl*);
    wcx.hInstance     = hInstance;
    wcx.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wcx.hbrBackground = NULL;
    wcx.lpszClassName = L"CustomListControl";

    return (RegisterClassExW(&wcx) != 0);
}

HWND CustomListControl::Create(HWND hParent, int x, int y, int width, int height, UINT_PTR id)
{
    HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(hParent, GWLP_HINSTANCE);
    if (!hInst) hInst = GetModuleHandleW(L"TSCBCore64.dll");
    if (!hInst) hInst = GetModuleHandleW(L"TSCBCore32.dll");
    if (!hInst) hInst = GetModuleHandleW(NULL);

    m_hWnd = CreateWindowExW(
        0, L"CustomListControl", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN,
        x, y, width, height,
        hParent, (HMENU)id, hInst, this
    );
    return m_hWnd;
}

// ---------------------------------------------------------------------------
// Column APIs
// ---------------------------------------------------------------------------
void CustomListControl::AddColumn(const std::wstring& title, int width, int align)
{
    CustomColumn col = { title, width, align, width };
    m_columns.push_back(col);
    m_activeFilters.resize(m_columns.size());
    UpdateScrollbars();
    Invalidate();
}

void CustomListControl::ClearColumns()
{
    m_columns.clear();
    m_activeFilters.clear();
    m_sortColIndex = -1;
    m_hoverHeaderColIndex = -1;
    m_pressedHeaderColIndex = -1;
    UpdateScrollbars();
    Invalidate();
}

void CustomListControl::SetColumnTitle(int colIndex, const std::wstring& title)
{
    if (colIndex >= 0 && colIndex < (int)m_columns.size())
    {
        m_columns[colIndex].title = title;
        Invalidate();
    }
}

void CustomListControl::SetColumnWidth(int colIndex, int width)
{
    if (colIndex >= 0 && colIndex < (int)m_columns.size())
    {
        m_columns[colIndex].width = width;
        m_columns[colIndex].defaultWidth = width;
        UpdateScrollbars();
        Invalidate();
    }
}

int CustomListControl::GetColumnWidth(int colIndex) const
{
    if (colIndex >= 0 && colIndex < (int)m_columns.size())
        return m_columns[colIndex].width;
    return 0;
}

void CustomListControl::SetColumnHidden(int colIndex, bool bHidden)
{
    if (colIndex >= 0 && colIndex < (int)m_columns.size())
    {
        if (m_columns[colIndex].isHidden != bHidden)
        {
            m_columns[colIndex].isHidden = bHidden;
            UpdateScrollbars();
            AutoFitLastColumn();
            Invalidate();
            if (m_hWnd && IsWindow(m_hWnd))
            {
                UpdateWindow(m_hWnd);
            }
        }
    }
}

bool CustomListControl::IsColumnHidden(int colIndex) const
{
    if (colIndex >= 0 && colIndex < (int)m_columns.size())
        return m_columns[colIndex].isHidden;
    return false;
}

void CustomListControl::SetColumnVisible(int colIndex, bool bVisible)
{
    SetColumnHidden(colIndex, !bVisible);
}

bool CustomListControl::IsColumnVisible(int colIndex) const
{
    return !IsColumnHidden(colIndex);
}

const std::wstring& CustomListControl::GetColumnTitle(int colIndex) const
{
    static const std::wstring s_empty = L"";
    if (colIndex >= 0 && colIndex < (int)m_columns.size())
        return m_columns[colIndex].title;
    return s_empty;
}

int CustomListControl::GetPrimaryLeftSectionWidth() const
{
    if (m_columns.empty()) return GetUsableWidth();
    int w = m_columns[0].width;
    if (m_columns.size() > 1 && (m_columns[0].title == L"No." || m_columns[0].title == L"#" || m_columns[0].title == L"No"))
    {
        w += m_columns[1].width;
    }
    return w;
}

void CustomListControl::AutoFitPrimaryColumn()
{
    if (!m_bAutoFitPrimary || m_columns.empty() || m_isResizing) return;
    int listW = GetUsableWidth();
    if (listW <= 0) return;

    size_t targetCol = 0;
    if (m_columns.size() > 1 && (m_columns[0].title == L"No." || m_columns[0].title == L"#" || m_columns[0].title == L"No"))
    {
        targetCol = 1;
    }

    // Reset other visible columns to their defined defaultWidths
    for (size_t c = 0; c < m_columns.size(); ++c)
    {
        if (m_columns[c].isHidden)
        {
            m_columns[c].width = 0;
            continue;
        }
        if (c != targetCol) m_columns[c].width = m_columns[c].defaultWidth;
    }

    int totalOther = 0;
    for (size_t c = 0; c < m_columns.size(); ++c)
    {
        if (m_columns[c].isHidden) continue;
        if (c != targetCol) totalOther += m_columns[c].width;
    }

    int avail = listW - GetGutterWidth();
    int minPrimary = 120;

    int newPrimaryW = avail - totalOther;
    if (newPrimaryW < minPrimary) newPrimaryW = minPrimary;

    if (!m_columns[targetCol].isHidden && m_columns[targetCol].width != newPrimaryW)
    {
        m_columns[targetCol].width = newPrimaryW;
    }
}

void CustomListControl::AutoFitLastColumn()
{
    if (m_bAutoFitPrimary)
    {
        AutoFitPrimaryColumn();
        return;
    }
    if (!m_bAutoFitLastColumn || m_columns.empty() || m_isResizing || !m_hWnd) return;

    RECT rcClient;
    GetClientRect(m_hWnd, &rcClient);
    int fullW = rcClient.right;
    if (fullW <= 0) return;

    // Find the last visible column
    int lastCol = -1;
    for (int i = (int)m_columns.size() - 1; i >= 0; --i)
    {
        if (!m_columns[i].isHidden)
        {
            lastCol = i;
            break;
        }
    }

    if (lastCol < 0) return; // All columns hidden

    // Reset earlier columns to their defined defaultWidths (or 0 if hidden)
    for (int c = 0; c < lastCol; ++c)
    {
        if (m_columns[c].isHidden)
        {
            m_columns[c].width = 0;
        }
        else
        {
            m_columns[c].width = m_columns[c].defaultWidth;
        }
    }

    int sumEarlier = 0;
    for (int c = 0; c < lastCol; ++c)
    {
        if (!m_columns[c].isHidden)
        {
            sumEarlier += m_columns[c].width;
        }
    }

    int avail = fullW - GetGutterWidth();
    int minLastColW = 60;

    int newLastW = avail - sumEarlier;
    if (newLastW < minLastColW) newLastW = minLastColW;

    m_columns[lastCol].width = newLastW;
}

const std::vector<std::wstring>& CustomListControl::GetActiveFilters(int colIndex) const
{
    static const std::vector<std::wstring> emptyFilters;
    if (colIndex >= 0 && colIndex < (int)m_activeFilters.size())
        return m_activeFilters[colIndex];
    return emptyFilters;
}

void CustomListControl::SetActiveFilters(int colIndex, const std::vector<std::wstring>& filters)
{
    if (colIndex >= 0 && colIndex < (int)m_activeFilters.size())
    {
        m_activeFilters[colIndex] = filters;
        Invalidate();
    }
}

void CustomListControl::ClearAllFilters()
{
    for (auto& filters : m_activeFilters)
    {
        filters.clear();
    }
    Invalidate();
}

// ---------------------------------------------------------------------------
// Standard Mode APIs
// ---------------------------------------------------------------------------
void CustomListControl::AddItem(const std::vector<std::wstring>& cells)
{
    m_items.push_back(cells);
    UpdateScrollbars();
    Invalidate();
}

void CustomListControl::SetCellText(int itemIndex, int subItemIndex, const std::wstring& text)
{
    if (itemIndex >= 0 && itemIndex < (int)m_items.size())
    {
        if (subItemIndex >= 0 && subItemIndex < (int)m_items[itemIndex].size())
        {
            m_items[itemIndex][subItemIndex] = text;
            Invalidate();
        }
    }
}

void CustomListControl::Clear()
{
    m_items.clear();
    m_selectedIndex = -1;
    m_selectedIndices.clear();
    m_checkedIndices.clear();
    m_anchorRow = -1;
    m_scrollY = 0;
    m_scrollX = 0;
    UpdateScrollbars();
    Invalidate();
}

int CustomListControl::GetItemCount() const
{
    return m_isVirtual ? m_itemCount : (int)m_items.size();
}

// ---------------------------------------------------------------------------
// Virtual Mode APIs
// ---------------------------------------------------------------------------
void CustomListControl::SetVirtualMode(GetCellTextCallback callback, void* pParam)
{
    m_isVirtual     = true;
    m_callback      = callback;
    m_callbackParam = pParam;
}

void CustomListControl::SetItemCount(int count)
{
    m_itemCount = count;
    if (m_selectedIndex >= count) m_selectedIndex = -1;
    UpdateScrollbars();
    Invalidate();
}

// ---------------------------------------------------------------------------
// Selection
// ---------------------------------------------------------------------------
void CustomListControl::SetSelectedIndex(int index, bool bEnsureVisible)
{
    int itemCount = GetItemCount();
    if (index < -1 || index >= itemCount) return;

    m_selectedIndex = index;
    m_selectedIndices.clear();
    m_selectedOrder.clear();
    if (index >= 0)
    {
        m_selectedIndices.insert(index);
        m_selectedOrder.push_back(index);
        if (bEnsureVisible)
        {
            EnsureVisible(index);
        }
    }
    Invalidate();

    if (m_hWnd && IsWindow(m_hWnd))
    {
        NMHDR nmhdr = { 0 };
        nmhdr.hwndFrom = m_hWnd;
        nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
        nmhdr.code     = LVN_ITEMCHANGED;
        SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
    }
}

void CustomListControl::SetMultiSelect(bool bEnable)
{
    m_isMultiSelect = bEnable;
    if (!bEnable)
    {
        m_selectedIndices.clear();
        m_selectedOrder.clear();
        if (m_selectedIndex >= 0)
        {
            m_selectedIndices.insert(m_selectedIndex);
            m_selectedOrder.push_back(m_selectedIndex);
        }
    }
    Invalidate();
}

std::vector<int> CustomListControl::GetSelectedIndices() const
{
    if (!m_isMultiSelect)
    {
        if (m_selectedIndex >= 0) return { m_selectedIndex };
        return {};
    }
    return m_selectedOrder;
}

void CustomListControl::SetSelectedIndices(const std::vector<int>& indices)
{
    m_selectedIndices.clear();
    m_selectedOrder.clear();
    int count = GetItemCount();
    for (int idx : indices)
    {
        if (idx >= 0 && idx < count)
        {
            if (m_selectedIndices.insert(idx).second)
            {
                m_selectedOrder.push_back(idx);
            }
        }
    }
    if (!m_selectedOrder.empty())
    {
        m_selectedIndex = m_selectedOrder.back();
        m_anchorRow = m_selectedIndex;
    }
    else
    {
        m_selectedIndex = -1;
        m_anchorRow = -1;
    }
    Invalidate();
}

void CustomListControl::SelectAll()
{
    m_selectedIndices.clear();
    m_selectedOrder.clear();
    int count = GetItemCount();
    for (int i = 0; i < count; ++i)
    {
        m_selectedIndices.insert(i);
        m_selectedOrder.push_back(i);
    }
    if (count > 0)
    {
        m_selectedIndex = count - 1;
        m_anchorRow = 0;
    }
    Invalidate();
}

void CustomListControl::ClearSelection()
{
    m_selectedIndices.clear();
    m_selectedOrder.clear();
    m_selectedIndex = -1;
    m_anchorRow = -1;
    Invalidate();
}

bool CustomListControl::IsRowSelected(int row) const
{
    if (m_isMultiSelect)
    {
        return m_selectedIndices.find(row) != m_selectedIndices.end();
    }
    return row == m_selectedIndex;
}

void CustomListControl::ToggleRowSelection(int row)
{
    if (row < 0 || row >= GetItemCount()) return;
    if (m_selectedIndices.find(row) != m_selectedIndices.end())
    {
        m_selectedIndices.erase(row);
        auto it = std::find(m_selectedOrder.begin(), m_selectedOrder.end(), row);
        if (it != m_selectedOrder.end()) m_selectedOrder.erase(it);

        if (m_selectedIndex == row)
        {
            m_selectedIndex = m_selectedOrder.empty() ? -1 : m_selectedOrder.back();
        }
    }
    else
    {
        m_selectedIndices.insert(row);
        m_selectedOrder.push_back(row);
        m_selectedIndex = row;
        m_anchorRow = row;
    }
    Invalidate();
}

// ---------------------------------------------------------------------------
// Selection Gutter APIs
// ---------------------------------------------------------------------------
void CustomListControl::SetShowSelectionGutter(bool bShow)
{
    m_bShowSelectionGutter = bShow;
    UpdateScrollbars();
    Invalidate();
}

void CustomListControl::SetItemChecked(int itemIndex, bool bChecked)
{
    if (bChecked)
    {
        m_checkedIndices.insert(itemIndex);
    }
    else
    {
        m_checkedIndices.erase(itemIndex);
    }
    Invalidate();
}

bool CustomListControl::IsItemChecked(int itemIndex) const
{
    return m_checkedIndices.count(itemIndex) > 0;
}

void CustomListControl::SetAllItemsChecked(bool bChecked)
{
    m_checkedIndices.clear();
    if (bChecked)
    {
        int count = GetItemCount();
        for (int i = 0; i < count; ++i)
        {
            m_checkedIndices.insert(i);
        }
    }
    Invalidate();
}

void CustomListControl::ClearCheckedItems()
{
    m_checkedIndices.clear();
    Invalidate();
}

std::vector<int> CustomListControl::GetCheckedIndices() const
{
    std::vector<int> result(m_checkedIndices.begin(), m_checkedIndices.end());
    std::sort(result.begin(), result.end());
    return result;
}

void CustomListControl::SetCheckedIndices(const std::vector<int>& indices)
{
    m_checkedIndices.clear();
    for (int idx : indices)
    {
        m_checkedIndices.insert(idx);
    }
    Invalidate();
}

int CustomListControl::GetCheckedCount() const
{
    return (int)m_checkedIndices.size();
}

// ---------------------------------------------------------------------------
// Focus & Layout
// ---------------------------------------------------------------------------
void CustomListControl::SetFocus()
{
    if (m_hWnd) ::SetFocus(m_hWnd);
}

void CustomListControl::Invalidate()
{
    if (m_hWnd) InvalidateRect(m_hWnd, NULL, FALSE);
}

void CustomListControl::Resize(int x, int y, int width, int height)
{
    if (m_hWnd) MoveWindow(m_hWnd, x, y, width, height, TRUE);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
RECT CustomListControl::GetListRect() const
{
    RECT rc = { 0, m_headerHeight, 0, 0 };
    if (m_hWnd)
    {
        RECT rcClient;
        GetClientRect(m_hWnd, &rcClient);
        rc.right  = rcClient.right - (m_vScroll.IsVisible() ? V_SCROLLBAR_WIDTH : 0);
        int rawBottom = rcClient.bottom - H_SCROLLBAR_HEIGHT;
        if (rawBottom < m_headerHeight) rawBottom = m_headerHeight;

        int availH = rawBottom - m_headerHeight;
        int numRows = (m_rowHeight > 0) ? (availH / m_rowHeight) : 0;
        if (numRows > 0)
        {
            rc.bottom = m_headerHeight + numRows * m_rowHeight;
        }
        else
        {
            rc.bottom = rawBottom;
        }
    }
    return rc;
}

int CustomListControl::GetUsableWidth() const
{
    RECT rc = GetListRect();
    return rc.right - rc.left;
}

int CustomListControl::GetVisibleRows() const
{
    RECT rc = GetListRect();
    int h = rc.bottom - rc.top;
    if (h < 1) return 1;
    return h / m_rowHeight;
}

std::wstring CustomListControl::GetCellText(int itemIndex, int subItemIndex) const
{
    if (m_isVirtual)
    {
        if (m_callback)
            return m_callback(itemIndex, subItemIndex, m_callbackParam);
        return L"";
    }
    if (itemIndex >= 0 && itemIndex < (int)m_items.size())
    {
        if (subItemIndex >= 0 && subItemIndex < (int)m_items[itemIndex].size())
            return m_items[itemIndex][subItemIndex];
    }
    return L"";
}

bool CustomListControl::GetCellRect(int itemIndex, int subItemIndex, RECT& rcCell) const
{
    if (itemIndex < 0 || itemIndex >= GetItemCount()) return false;
    if (subItemIndex < 0 || subItemIndex >= (int)m_columns.size()) return false;
    if (m_columns[subItemIndex].isHidden) return false;

    int yTop = m_headerHeight + (itemIndex - m_scrollY) * m_rowHeight;
    int xAccum = GetGutterWidth() - m_scrollX;
    for (int c = 0; c < subItemIndex; ++c)
    {
        if (m_columns[c].isHidden) continue;
        xAccum += m_columns[c].width;
    }
    rcCell.left = xAccum;
    rcCell.top = yTop;
    rcCell.right = xAccum + m_columns[subItemIndex].width;
    rcCell.bottom = yTop + m_rowHeight;
    return true;
}

// ---------------------------------------------------------------------------
// Child Scrollbar: Create, Layout, Theme
// ---------------------------------------------------------------------------
void CustomListControl::CreateScrollbars()
{
    m_vScroll.SetOrientation(ScrollBarOrientation::Vertical);
    m_hScroll.SetOrientation(ScrollBarOrientation::Horizontal);
    m_vScroll.SetGutterColor(CustomUITheme::DarkBackground);
    m_hScroll.SetGutterColor(CustomUITheme::DarkBackground);
}

void CustomListControl::ApplyScrollbarTheme()
{
}

void CustomListControl::LayoutScrollbars()
{
    if (!m_hWnd) return;

    RECT rcClient;
    GetClientRect(m_hWnd, &rcClient);
    int cw = rcClient.right;
    int ch = rcClient.bottom;
    int clientAreaH = ch;
    if (clientAreaH < m_headerHeight) clientAreaH = m_headerHeight;

    // Determine which scrollbars should be visible
    int totalColsWidth = 0;
    for (const auto& col : m_columns)
    {
        if (!col.isHidden) totalColsWidth += col.width;
    }

    int itemCount = GetItemCount();
    int innerH    = clientAreaH - H_SCROLLBAR_HEIGHT;  // height above bottom tray
    int innerW    = cw - V_SCROLLBAR_WIDTH;            // width when vscroll visible

    // Need vertical? (exact integer row capacity above bottom tray)
    int visRows = (std::max)(0, innerH - m_headerHeight) / m_rowHeight;
    bool needV  = (itemCount > visRows);

    // Total content width including selection gutter (checkbox column)
    int availForCols = (needV ? innerW : cw) - GetGutterWidth();
    // Need horizontal scrolling?
    bool needH  = (totalColsWidth > availForCols);

    m_vScroll.SetVisible(needV);
    m_hScroll.SetVisible(needH);

    int rightEdge  = cw - V_SCROLLBAR_WIDTH;
    int bottomEdge = clientAreaH - H_SCROLLBAR_HEIGHT;

    // Vertical scrollbar occupies the vertical tray
    RECT rcV = { rightEdge, m_headerHeight + 1, cw, bottomEdge };
    m_vScroll.SetBounds(rcV);

    // Horizontal scrollbar occupies the bottom tray
    RECT rcH = { 0, bottomEdge, cw, clientAreaH };
    m_hScroll.SetBounds(rcH);
}

// ---------------------------------------------------------------------------
// UpdateScrollbars
// ---------------------------------------------------------------------------
void CustomListControl::UpdateScrollbars()
{
    if (!m_hWnd) return;

    AutoFitLastColumn();
    LayoutScrollbars();
    AutoFitLastColumn();
    LayoutScrollbars();

    RECT rc = GetListRect();
    int listW     = rc.right - rc.left;
    int listH     = rc.bottom - rc.top;
    int visRows   = (m_rowHeight > 0) ? (listH / m_rowHeight) : 1;
    if (visRows < 1) visRows = 1;
    int itemCount = GetItemCount();

    int totalColsWidth = 0;
    for (const auto& col : m_columns)
    {
        if (!col.isHidden) totalColsWidth += col.width;
    }

    // --- Vertical scrollbar ---
    m_vScroll.SetRange(0, itemCount > 0 ? itemCount - 1 : 0, visRows);
    m_vScroll.SetPos(m_scrollY);
    m_scrollY = m_vScroll.GetPos();

    // --- Horizontal scrollbar ---
    int availW = listW - GetGutterWidth();
    if (availW < 1) availW = 1;
    bool needH = (totalColsWidth > availW);
    if (needH)
    {
        m_hScroll.SetRange(0, totalColsWidth - 1, availW);
        m_hScroll.SetPos(m_scrollX);
        m_scrollX = m_hScroll.GetPos();
        m_hScroll.SetVisible(true);
    }
    else
    {
        m_hScroll.SetRange(0, 0, availW);
        m_hScroll.SetPos(0);
        m_scrollX = 0;
        m_hScroll.SetVisible(false);
    }
}

// ---------------------------------------------------------------------------
// Window Procedure
// ---------------------------------------------------------------------------
LRESULT CALLBACK CustomListControl::WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CustomListControl* pThis = (CustomListControl*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);

    if (uMsg == WM_NCCREATE)
    {
        LPCREATESTRUCTW pCreate = (LPCREATESTRUCTW)lParam;
        pThis = (CustomListControl*)pCreate->lpCreateParams;
        SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)pThis);
        pThis->m_hWnd = hWnd;
    }

    if (pThis)
        return pThis->HandleMessage(uMsg, wParam, lParam);

    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

LRESULT CustomListControl::HandleMessage(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
    {
        ApplyScrollbarTheme();
        Invalidate();
        return 0;
    }

    case WM_CREATE:
    {
        CreateScrollbars();
        return 0;
    }

    case WM_CHAR:
    {
        wchar_t ch = (wchar_t)wParam;
        if (ch < 32) break; // Ignore control codes (handled in WM_KEYDOWN)

        bool bCtrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool bAlt  = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (bCtrl || bAlt) break;

        if (m_bExplorerJumpNavigation)
        {
            JumpToNextByPrefix(ch);
            return 0;
        }
        break;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(m_hWnd, &ps);

        RECT rcClient;
        GetClientRect(m_hWnd, &rcClient);
        int width  = rcClient.right  - rcClient.left;
        int height = rcClient.bottom - rcClient.top;

        if (width <= 0 || height <= 0)
        {
            EndPaint(m_hWnd, &ps);
            return 0;
        }

        // Double-buffered off-screen DC
        HDC hMemDC       = CreateCompatibleDC(hdc);
        HBITMAP hMemBmp  = CreateCompatibleBitmap(hdc, width, height);
        HBITMAP hOldBmp  = (HBITMAP)SelectObject(hMemDC, hMemBmp);

        HFONT hOldFont = NULL;
        if (hUIFont) hOldFont = (HFONT)SelectObject(hMemDC, hUIFont);

        // ALWAYS set background mode to transparent immediately.
        // This fixes the white-box empty list header label glitch.
        SetBkMode(hMemDC, TRANSPARENT);

        // Theme colors
        COLORREF bgCol       = CustomUITheme::DarkBackground;
        COLORREF textCol     = CustomUITheme::TextPrimary;
        COLORREF headerBgCol = CustomUITheme::DarkHeaderBackground;
        COLORREF dividerCol  = RGB(65,  65,  65);

        // Background fill for the entire client area
        RECT rcClientFill = { 0, 0, width, height };
        HBRUSH hbrBg = CreateSolidBrush(bgCol);
        FillRect(hMemDC, &rcClientFill, hbrBg);
        DeleteObject(hbrBg);

        RECT rcList = GetListRect();
        int listW = rcList.right - rcList.left;
        bool hasV = m_vScroll.IsVisible();
        bool hasH = m_hScroll.IsVisible();

        int itemCount  = GetItemCount();
        int visibleRows = (m_rowHeight > 0) ? ((int)(rcList.bottom - rcList.top) / m_rowHeight) : 1;
        int startRow   = m_scrollY;
        int endRow     = (std::min)(itemCount, startRow + visibleRows);
        if (endRow > itemCount) endRow = itemCount;

        // --- Draw row cells with strict GDI clipping to rcList ---
        int savedDCRows = SaveDC(hMemDC);
        IntersectClipRect(hMemDC, 0, m_headerHeight, listW, rcList.bottom);

        int totalColsWidth = 0;
        for (const auto& col : m_columns) totalColsWidth += col.width;
        int rightOfColumns = GetGutterWidth() - m_scrollX + totalColsWidth;
        int rowPillRight = (std::max)(listW - 4, rightOfColumns);
        if (rowPillRight < 4) rowPillRight = 4;

        // Pass 1: Draw Row Pill Highlight & Selection background
        for (int r = startRow; r < endRow; ++r)
        {
            bool isRowSel = IsRowSelected(r);
            bool isRowHover = (r == m_hoveredRow && !isRowSel);
            int yTop = m_headerHeight + (r - m_scrollY) * m_rowHeight;
            RECT rcRow = { 4, yTop + 1, rowPillRight, yTop + m_rowHeight - 1 };

            if (m_rowBgCallback)
            {
                if (m_rowBgCallback(hMemDC, r, rcRow, isRowSel, isRowHover, m_rowBgCallbackParam))
                {
                    continue;
                }
            }

            if (isRowSel || isRowHover)
            {
                COLORREF pillCol = isRowSel ? RGB(35, 65, 105) : RGB(38, 38, 44);
                HBRUSH hPillBr = CreateSolidBrush(pillCol);
                HPEN hPillPen = CreatePen(PS_SOLID, 1, pillCol);
                HBRUSH hOldBr = (HBRUSH)SelectObject(hMemDC, hPillBr);
                HPEN hOldP = (HPEN)SelectObject(hMemDC, hPillPen);

                RoundRect(hMemDC, rcRow.left, rcRow.top, rcRow.right, rcRow.bottom, 6, 6);

                SelectObject(hMemDC, hOldBr);
                SelectObject(hMemDC, hOldP);
                DeleteObject(hPillBr);
                DeleteObject(hPillPen);
            }
        }

        // Pass 2: Draw unified vertical column separators top-to-bottom down to the horizontal scrollbar tray
        if (m_bShowVerticalDividers)
        {
            int trayTop = (std::max)(m_headerHeight, height - H_SCROLLBAR_HEIGHT);
            int savedDivDC = SaveDC(hMemDC);
            SelectClipRgn(hMemDC, NULL);
            IntersectClipRect(hMemDC, 0, m_headerHeight, listW, trayTop);

            HPEN hPen    = CreatePen(PS_SOLID, 1, dividerCol);
            HPEN hOldPen = (HPEN)SelectObject(hMemDC, hPen);

            if (m_bShowSelectionGutter)
            {
                int xGutter = GetGutterWidth();
                MoveToEx(hMemDC, xGutter, m_headerHeight, NULL);
                LineTo(hMemDC, xGutter, trayTop);
            }

            int xAccumDiv = GetGutterWidth() - m_scrollX;
            for (size_t c = 0; c < m_columns.size() - 1; ++c)
            {
                if (m_columns[c].isHidden) continue;
                xAccumDiv += m_columns[c].width;
                if (xAccumDiv > GetGutterWidth() && xAccumDiv < listW)
                {
                    MoveToEx(hMemDC, xAccumDiv, m_headerHeight, NULL);
                    LineTo(hMemDC, xAccumDiv, trayTop);
                }
            }

            SelectObject(hMemDC, hOldPen);
            DeleteObject(hPen);
            RestoreDC(hMemDC, savedDivDC);
        }

        // Pass 3: Draw row cells (checkboxes, text, buttons)
        for (int r = startRow; r < endRow; ++r)
        {
            int yTop = m_headerHeight + (r - m_scrollY) * m_rowHeight;
            bool isRowSel = IsRowSelected(r);

            // Draw Checkbox in Selection Gutter
            if (m_bShowSelectionGutter)
            {
                const int chkSize = 16;
                int chkX = (GetGutterWidth() - chkSize) / 2;
                int chkY = yTop + (m_rowHeight - chkSize) / 2;
                RECT rcChk = { chkX, chkY, chkX + chkSize, chkY + chkSize };

                bool bChecked = IsItemChecked(r);
                bool isHover = (r == m_hoveredRow);
                UITheme::DrawCheckbox(hMemDC, rcChk, bChecked, isHover, false);
            }

            COLORREF rowTextCol = isRowSel ? RGB(255, 255, 255) : textCol;
            for (size_t c_chk = 0; c_chk < m_columns.size(); ++c_chk)
            {
                std::wstring chkText = GetCellText(r, (int)c_chk);
                if (chkText == L"Missing Stock" || chkText == L"Broken")
                {
                    rowTextCol = RGB(255, 100, 100);
                    break;
                }
                else if (chkText == L"Corrupted Stock")
                {
                    rowTextCol = RGB(255, 128, 64);
                    break;
                }
                else if (chkText == L"Missing Shape")
                {
                    rowTextCol = RGB(255, 175, 50);
                    break;
                }
                else if (chkText == L"Corrupted Shape")
                {
                    rowTextCol = RGB(255, 110, 180);
                    break;
                }
                else if (chkText == L"Fixed")
                {
                    rowTextCol = RGB(50, 205, 100);
                    break;
                }
            }
            SetTextColor(hMemDC, rowTextCol);

            int xAccum = GetGutterWidth() - m_scrollX;
            for (size_t c = 0; c < m_columns.size(); ++c)
            {
                if (m_columns[c].isHidden) continue;
                int colWidth = m_columns[c].width;
                RECT rcCell  = { xAccum, yTop, xAccum + colWidth, yTop + m_rowHeight };

                if (rcCell.right > GetGutterWidth() && rcCell.left < listW)
                {
                    if (m_drawCellCallback)
                    {
                        bool isCellHovered = (r == m_hoveredRow && (int)c == m_hoveredCol);
                        if (m_drawCellCallback(hMemDC, r, (int)c, rcCell, isRowSel, isCellHovered, m_drawCellCallbackParam))
                        {
                            xAccum += colWidth;
                            continue;
                        }
                    }

                    std::wstring cellText = GetCellText(r, (int)c);
                    if (m_columns[c].title == L"Orientation")
                    {
                        RECT rcBtn = rcCell;
                        rcBtn.left   += 4;
                        rcBtn.top    += 3;
                        rcBtn.right  -= 4;
                        rcBtn.bottom -= 3;

                        if (rcBtn.right > listW - 4) rcBtn.right = listW - 4;
                        if (rcBtn.left < GetGutterWidth() + 4) rcBtn.left = GetGutterWidth() + 4;
                        if (rcBtn.left < rcBtn.right)
                        {
                            bool isHovered = (r == m_hoveredRow && (int)c == m_hoveredCol);
                            bool isPressed = (r == m_pressedRow && (int)c == m_pressedCol);

                            COLORREF btnBg = RGB(45, 45, 45);
                            COLORREF btnBorder = RGB(70, 70, 70);
                            COLORREF btnTextCol = RGB(240, 240, 240);

                            if (isPressed)
                            {
                                btnBg = RGB(35, 35, 35);
                                btnBorder = RGB(50, 50, 50);
                            }
                            else if (isHovered)
                            {
                                btnBg = RGB(55, 55, 55);
                                btnBorder = RGB(90, 90, 90);
                            }

                            HBRUSH hbrBtn = CreateSolidBrush(btnBg);
                            HPEN hpenBtn = CreatePen(PS_SOLID, 1, btnBorder);
                            HGDIOBJ oldBrush = SelectObject(hMemDC, hbrBtn);
                            HGDIOBJ oldPen = SelectObject(hMemDC, hpenBtn);

                            RoundRect(hMemDC, rcBtn.left, rcBtn.top, rcBtn.right, rcBtn.bottom, 4, 4);

                            SelectObject(hMemDC, oldBrush);
                            SelectObject(hMemDC, oldPen);
                            DeleteObject(hbrBtn);
                            DeleteObject(hpenBtn);

                            if (cellText == L"Flipped")
                            {
                                btnTextCol = RGB(100, 200, 255);
                            }

                            COLORREF oldTxt = SetTextColor(hMemDC, btnTextCol);
                            int oldBkMode = SetBkMode(hMemDC, TRANSPARENT);

                            UINT btnFmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
                            DrawTextW(hMemDC, cellText.c_str(), -1, &rcBtn, btnFmt);

                            SetTextColor(hMemDC, oldTxt);
                            SetBkMode(hMemDC, oldBkMode);

                            xAccum += colWidth;
                            continue;
                        }
                    }

                    RECT rcText = rcCell;
                    rcText.left  += 8;
                    rcText.right -= 8;
                    if (rcText.right > listW - 8) rcText.right = listW - 8;
                    if (rcText.left < GetGutterWidth() + 8) rcText.left = GetGutterWidth() + 8;

                    bool bShowInlineCopy = (m_inlineCopyCol >= 0 && (int)c == m_inlineCopyCol &&
                        (r == m_hoveredRow || (r == m_copiedRow && (int)c == m_copiedCol && (GetTickCount64() - m_copiedTick < 1200))));

                    RECT rcCopyBtn = { 0 };
                    if (bShowInlineCopy)
                    {
                        rcCopyBtn.right = rcCell.right - 4;
                        if (rcCopyBtn.right > listW - 4) rcCopyBtn.right = listW - 4;
                        rcCopyBtn.left = rcCopyBtn.right - 20;
                        rcCopyBtn.top = rcCell.top + (m_rowHeight - 18) / 2;
                        rcCopyBtn.bottom = rcCopyBtn.top + 18;
                        if (rcCopyBtn.left < rcText.left) rcCopyBtn.left = rcText.left;

                        if (rcCopyBtn.left < rcCopyBtn.right)
                        {
                            rcText.right = rcCopyBtn.left - 4;
                        }
                    }

                    if (rcText.right < rcText.left) rcText.right = rcCell.right;

                    UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
                    if (m_columns[c].align == 1) fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
                    else if (m_columns[c].align == 2) fmt = DT_RIGHT  | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;

                    if ((c == 0 || c == 1) && cellText.rfind(L"● ", 0) == 0)
                    {
                        int dotRadius = 4;
                        int dotX = rcText.left + dotRadius + 1;
                        int dotY = (rcText.top + rcText.bottom) / 2;
                        
                        COLORREF dotCol = RGB(0, 160, 255); // Crisp Bright Blue
                        HBRUSH hbrDot = CreateSolidBrush(dotCol);
                        HPEN hpenDot = CreatePen(PS_SOLID, 1, dotCol);
                        HGDIOBJ oldBr = SelectObject(hMemDC, hbrDot);
                        HGDIOBJ oldPn = SelectObject(hMemDC, hpenDot);
                        
                        Ellipse(hMemDC, dotX - dotRadius, dotY - dotRadius, dotX + dotRadius + 1, dotY + dotRadius + 1);
                        
                        SelectObject(hMemDC, oldBr);
                        SelectObject(hMemDC, oldPn);
                        DeleteObject(hbrDot);
                        DeleteObject(hpenDot);

                        rcText.left += (dotRadius * 2 + 6);
                        std::wstring cleanText = cellText.substr(2);
                        DrawTextW(hMemDC, cleanText.c_str(), -1, &rcText, fmt);
                    }
                    else
                    {
                        DrawTextW(hMemDC, cellText.c_str(), -1, &rcText, fmt);
                    }

                    if (bShowInlineCopy && rcCopyBtn.left < rcCopyBtn.right)
                    {
                        if (!m_hFontCopyIcon)
                        {
                            LOGFONTW lf = { 0 };
                            lf.lfHeight = -MulDiv(9 * 10, GetDpiForSystem(), 720);
                            lf.lfWeight = FW_NORMAL;
                            lf.lfCharSet = DEFAULT_CHARSET;
                            lf.lfQuality = CLEARTYPE_QUALITY;
                            wcscpy_s(lf.lfFaceName, L"Segoe Fluent Icons");
                            m_hFontCopyIcon = CreateFontIndirectW(&lf);
                            if (!m_hFontCopyIcon)
                            {
                                wcscpy_s(lf.lfFaceName, L"Segoe MDL2 Assets");
                                m_hFontCopyIcon = CreateFontIndirectW(&lf);
                            }
                        }

                        bool isRecentlyCopied = (r == m_copiedRow && (int)c == m_copiedCol && (GetTickCount64() - m_copiedTick < 1200));

                        if (isRecentlyCopied)
                        {
                            COLORREF copyBg = RGB(30, 140, 60); // Green success
                            COLORREF copyBorder = RGB(50, 180, 80);
                            HBRUSH hbrCopy = CreateSolidBrush(copyBg);
                            HPEN hpenCopy = CreatePen(PS_SOLID, 1, copyBorder);
                            HGDIOBJ oldBC = SelectObject(hMemDC, hbrCopy);
                            HGDIOBJ oldPC = SelectObject(hMemDC, hpenCopy);
                            RoundRect(hMemDC, rcCopyBtn.left, rcCopyBtn.top, rcCopyBtn.right, rcCopyBtn.bottom, 4, 4);
                            SelectObject(hMemDC, oldBC);
                            SelectObject(hMemDC, oldPC);
                            DeleteObject(hbrCopy);
                            DeleteObject(hpenCopy);

                            HFONT hOldFI = m_hFontCopyIcon ? (HFONT)SelectObject(hMemDC, m_hFontCopyIcon) : NULL;
                            COLORREF oldTC = SetTextColor(hMemDC, RGB(255, 255, 255));
                            DrawTextW(hMemDC, L"\xE73E", -1, &rcCopyBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                            SetTextColor(hMemDC, oldTC);
                            if (hOldFI) SelectObject(hMemDC, hOldFI);
                        }
                        else
                        {
                            bool isHoverBtn = (m_bHoverCopyBtn && r == m_hoveredRow);
                            COLORREF copyBg = isHoverBtn ? RGB(55, 55, 62) : RGB(40, 40, 45);
                            COLORREF copyBorder = isHoverBtn ? RGB(110, 110, 125) : RGB(65, 65, 70);
                            HBRUSH hbrCopy = CreateSolidBrush(copyBg);
                            HPEN hpenCopy = CreatePen(PS_SOLID, 1, copyBorder);
                            HGDIOBJ oldBC = SelectObject(hMemDC, hbrCopy);
                            HGDIOBJ oldPC = SelectObject(hMemDC, hpenCopy);
                            RoundRect(hMemDC, rcCopyBtn.left, rcCopyBtn.top, rcCopyBtn.right, rcCopyBtn.bottom, 4, 4);
                            SelectObject(hMemDC, oldBC);
                            SelectObject(hMemDC, oldPC);
                            DeleteObject(hbrCopy);
                            DeleteObject(hpenCopy);

                            HFONT hOldFI = m_hFontCopyIcon ? (HFONT)SelectObject(hMemDC, m_hFontCopyIcon) : NULL;
                            COLORREF oldTC = SetTextColor(hMemDC, isHoverBtn ? RGB(255, 255, 255) : RGB(190, 190, 190));
                            DrawTextW(hMemDC, L"\xE8C8", -1, &rcCopyBtn, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                            SetTextColor(hMemDC, oldTC);
                            if (hOldFI) SelectObject(hMemDC, hOldFI);
                        }
                    }
                }

                xAccum += colWidth;
            }
        }

        RestoreDC(hMemDC, savedDCRows);

        // Dedicated right vertical tray bar (always visible for clean grounded frame)
        COLORREF vTrayBg = RGB(28, 28, 28);
        RECT rcGutterV = { width - V_SCROLLBAR_WIDTH, m_headerHeight, width, height - H_SCROLLBAR_HEIGHT };
        HBRUSH hbrGutterV = CreateSolidBrush(vTrayBg);
        FillRect(hMemDC, &rcGutterV, hbrGutterV);
        DeleteObject(hbrGutterV);

        // Subtle 1px divider line along the left of the vertical tray
        HPEN hPenVTray = CreatePen(PS_SOLID, 1, RGB(42, 42, 42));
        HPEN hOldPenVTray = (HPEN)SelectObject(hMemDC, hPenVTray);
        MoveToEx(hMemDC, width - V_SCROLLBAR_WIDTH, m_headerHeight, NULL);
        LineTo(hMemDC, width - V_SCROLLBAR_WIDTH, height - H_SCROLLBAR_HEIGHT);
        SelectObject(hMemDC, hOldPenVTray);
        DeleteObject(hPenVTray);

        // Dedicated bottom horizontal tray bar (always visible for clean grounded frame)
        COLORREF hTrayBg = RGB(28, 28, 28);
        RECT rcGutterH = { 0, height - H_SCROLLBAR_HEIGHT, width, height };
        HBRUSH hbrGutterH = CreateSolidBrush(hTrayBg);
        FillRect(hMemDC, &rcGutterH, hbrGutterH);
        DeleteObject(hbrGutterH);

        // Subtle 1px divider line along the top of the horizontal tray
        HPEN hPenTray = CreatePen(PS_SOLID, 1, RGB(42, 42, 42));
        HPEN hOldPenTray = (HPEN)SelectObject(hMemDC, hPenTray);
        MoveToEx(hMemDC, 0, height - H_SCROLLBAR_HEIGHT, NULL);
        LineTo(hMemDC, width, height - H_SCROLLBAR_HEIGHT);
        SelectObject(hMemDC, hOldPenTray);
        DeleteObject(hPenTray);

        // --- Draw header background ---
        RECT rcHeader = { 0, 0, width, m_headerHeight };
        HBRUSH hbrHeader = CreateSolidBrush(headerBgCol);
        FillRect(hMemDC, &rcHeader, hbrHeader);
        DeleteObject(hbrHeader);

        // Master Tri-State Vector Checkbox in Header Gutter
        if (m_bShowSelectionGutter)
        {
            RECT rcGutterHdr = { 0, 0, GetGutterWidth(), m_headerHeight };
            if (m_bPressedGutterHeader)
            {
                HBRUSH hbrHdr = CreateSolidBrush(RGB(55, 55, 55));
                FillRect(hMemDC, &rcGutterHdr, hbrHdr);
                DeleteObject(hbrHdr);
            }
            else if (m_bHoverGutterHeader)
            {
                HBRUSH hbrHdr = CreateSolidBrush(RGB(45, 45, 45));
                FillRect(hMemDC, &rcGutterHdr, hbrHdr);
                DeleteObject(hbrHdr);
            }

            int totalItems = GetItemCount();
            int checkedCount = GetCheckedCount();

            const int chkSize = 16;
            int chkX = (GetGutterWidth() - chkSize) / 2;
            int chkY = (m_headerHeight - chkSize) / 2;
            RECT rcChk = { chkX, chkY, chkX + chkSize, chkY + chkSize };

            bool isAllChecked = (checkedCount == totalItems && totalItems > 0);
            bool isIndeterminate = (checkedCount > 0 && !isAllChecked);
            UITheme::DrawCheckbox(hMemDC, rcChk, isAllChecked, m_bHoverGutterHeader, isIndeterminate);
        }
 
        SetTextColor(hMemDC, CustomUITheme::TextPrimary);
        int xAccumH = GetGutterWidth() - m_scrollX;
        int headerRightLimit = width;

        // Find last visible column index
        int lastVisCol = -1;
        for (int i = (int)m_columns.size() - 1; i >= 0; --i)
        {
            if (!m_columns[i].isHidden) { lastVisCol = i; break; }
        }

        for (size_t c = 0; c < m_columns.size(); ++c)
        {
            if (m_columns[c].isHidden) continue;
            int colWidth = m_columns[c].width;
            RECT rcCell  = { xAccumH, 0, xAccumH + colWidth, m_headerHeight };
            if ((int)c == lastVisCol && m_bAutoFitLastColumn && rcCell.right < headerRightLimit)
            {
                rcCell.right = headerRightLimit;
            }
 
            if (rcCell.right > GetGutterWidth() && rcCell.left < width)
            {
                bool isSeqNoCol = (c == 0 && (m_columns[c].title == L"#" || m_columns[c].title == L"No." || m_columns[c].title == L"No"));

                // Split the cell into Left (Sort) and Right (Dropdown) zones
                RECT rcLeftHighlight = rcCell;
                RECT rcRightHighlight = rcCell;
                if (!isSeqNoCol)
                {
                    rcLeftHighlight.right -= 20;
                    rcRightHighlight.left = rcRightHighlight.right - 20;
                }
                else
                {
                    rcRightHighlight = { 0, 0, 0, 0 };
                }
 
                COLORREF leftBgColor = CLR_INVALID;
                COLORREF rightBgColor = CLR_INVALID;
 
                if ((int)c == m_pressedHeaderColIndex)
                {
                    if (m_pressedHeaderInDropdown && !isSeqNoCol)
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
                else if ((int)c == m_hoverHeaderColIndex)
                {
                    leftBgColor = RGB(45, 45, 45);
                    if (m_hoverHeaderInDropdown && !isSeqNoCol)
                    {
                        rightBgColor = RGB(55, 55, 55);
                    }
                    else
                    {
                        rightBgColor = RGB(45, 45, 45);
                    }
                }
 
                if (leftBgColor != CLR_INVALID)
                {
                    HBRUSH hbrLeft = CreateSolidBrush(leftBgColor);
                    FillRect(hMemDC, &rcLeftHighlight, hbrLeft);
                    DeleteObject(hbrLeft);
                }
                if (rightBgColor != CLR_INVALID && !isSeqNoCol)
                {
                    HBRUSH hbrRight = CreateSolidBrush(rightBgColor);
                    FillRect(hMemDC, &rcRightHighlight, hbrRight);
                    DeleteObject(hbrRight);
                }
 
                RECT rcText = rcCell;
                if (isSeqNoCol || m_columns[c].align == 1)
                {
                    rcText.left  += 2;
                    rcText.right -= 2;
                    if (rcText.left < GetGutterWidth() + 2) rcText.left = GetGutterWidth() + 2;
                }
                else
                {
                    rcText.left  += 8;
                    rcText.right -= 22;
                    if (rcText.right < rcText.left) rcText.right = rcCell.right - 4;
                    if (rcText.left < GetGutterWidth() + 8) rcText.left = GetGutterWidth() + 8;
                }

                UINT headerFmt = (m_columns[c].align == 1 || isSeqNoCol) ? (DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX) :
                                 ((m_columns[c].align == 2) ? (DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX) :
                                                              (DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX));
                DrawTextW(hMemDC, m_columns[c].title.c_str(), -1, &rcText, headerFmt);

                if ((int)c == m_hoverHeaderColIndex && !isSeqNoCol)
                {
                    SIZE size;
                    GetTextExtentPoint32W(hMemDC, m_columns[c].title.c_str(), (int)m_columns[c].title.length(), &size);
                    int arrowX = rcText.left + size.cx + 8;
                    int arrowY = m_headerHeight / 2;

                    if (arrowX + 4 < rcLeftHighlight.right)
                    {
                        COLORREF arrowColor = RGB(160, 160, 160);
                        HPEN hArrowPen = CreatePen(PS_SOLID, 1, arrowColor);
                        HPEN hOldArrowPen = (HPEN)SelectObject(hMemDC, hArrowPen);
                        HBRUSH hArrowBrush = CreateSolidBrush(arrowColor);
                        HBRUSH hOldArrowBrush = (HBRUSH)SelectObject(hMemDC, hArrowBrush);

                        POINT pts[3];
                        bool ascending = ((int)c == m_sortColIndex) ? m_sortAscending : true;
                        if (ascending)
                        {
                            pts[0] = { arrowX, arrowY - 2 };
                            pts[1] = { arrowX - 3, arrowY + 2 };
                            pts[2] = { arrowX + 3, arrowY + 2 };
                        }
                        else
                        {
                            pts[0] = { arrowX, arrowY + 2 };
                            pts[1] = { arrowX - 3, arrowY - 2 };
                            pts[2] = { arrowX + 3, arrowY - 2 };
                        }
                        Polygon(hMemDC, pts, 3);

                        SelectObject(hMemDC, hOldArrowPen);
                        DeleteObject(hArrowPen);
                        SelectObject(hMemDC, hOldArrowBrush);
                        DeleteObject(hArrowBrush);
                    }
                }

                if ((int)c == m_hoverHeaderColIndex && !isSeqNoCol)
                {
                    HPEN hDivPen = CreatePen(PS_SOLID, 1, RGB(80, 80, 80));
                    HPEN hOldDivPen = (HPEN)SelectObject(hMemDC, hDivPen);
                    MoveToEx(hMemDC, rcCell.right - 20, 0, NULL);
                    LineTo(hMemDC, rcCell.right - 20, m_headerHeight);
                    SelectObject(hMemDC, hOldDivPen);
                    DeleteObject(hDivPen);

                    int arrowX = rcCell.right - 10;
                    int arrowY = m_headerHeight / 2;

                    COLORREF arrowColor = RGB(160, 160, 160);
                    HPEN hArrowPen = CreatePen(PS_SOLID, 1, arrowColor);
                    HPEN hOldArrowPen = (HPEN)SelectObject(hMemDC, hArrowPen);
                    HBRUSH hArrowBrush = CreateSolidBrush(arrowColor);
                    HBRUSH hOldArrowBrush = (HBRUSH)SelectObject(hMemDC, hArrowBrush);

                    POINT pts[3];
                    pts[0] = { arrowX, arrowY + 2 };
                    pts[1] = { arrowX - 3, arrowY - 2 };
                    pts[2] = { arrowX + 3, arrowY - 2 };
                    Polygon(hMemDC, pts, 3);

                    SelectObject(hMemDC, hOldArrowPen);
                    DeleteObject(hArrowPen);
                    SelectObject(hMemDC, hOldArrowBrush);
                    DeleteObject(hArrowBrush);
                }
            }
            xAccumH += colWidth;
        }

        // Draw vertical column separators in header
        HPEN hPenHDiv = CreatePen(PS_SOLID, 1, dividerCol);
        HPEN hOldPenHDiv = (HPEN)SelectObject(hMemDC, hPenHDiv);
        if (m_bShowSelectionGutter)
        {
            int xGutter = GetGutterWidth();
            MoveToEx(hMemDC, xGutter, 0, NULL);
            LineTo(hMemDC, xGutter, m_headerHeight);
        }
        int xAccumHDiv = GetGutterWidth() - m_scrollX;
        for (size_t c = 0; c < m_columns.size() - 1; ++c)
        {
            if (m_columns[c].isHidden) continue;
            xAccumHDiv += m_columns[c].width;
            if (xAccumHDiv > GetGutterWidth() && xAccumHDiv < width)
            {
                MoveToEx(hMemDC, xAccumHDiv, 0, NULL);
                LineTo(hMemDC, xAccumHDiv, m_headerHeight);
            }
        }
        SelectObject(hMemDC, hOldPenHDiv);
        DeleteObject(hPenHDiv);

        // Horizontal divider under header (extended to full width)
        HPEN hDivHeader = CreatePen(PS_SOLID, 1, dividerCol);
        HPEN hOldDivH = (HPEN)SelectObject(hMemDC, hDivHeader);
        MoveToEx(hMemDC, 0, m_headerHeight, NULL);
        LineTo(hMemDC, width, m_headerHeight);
        SelectObject(hMemDC, hOldDivH);
        DeleteObject(hDivHeader);

        if (hOldFont) SelectObject(hMemDC, hOldFont);

        // Blit back buffer
        
        // Draw Drop Target Insertion Indicator Line if dragging
        if (m_dropTargetIndex >= 0)
        {
            int yLine = m_headerHeight + (m_dropTargetIndex - m_scrollY) * m_rowHeight;
            if (yLine >= m_headerHeight && yLine <= height)
            {
                // Vibrant Accent Blue line
                HPEN hPenLine = CreatePen(PS_SOLID, 3, RGB(0, 150, 255));
                HPEN hOldP = (HPEN)SelectObject(hMemDC, hPenLine);
                MoveToEx(hMemDC, 4, yLine, NULL);
                LineTo(hMemDC, width - 4, yLine);
                SelectObject(hMemDC, hOldP);
                DeleteObject(hPenLine);

                // Left arrow indicator ◄
                POINT ptLeft[3] = { { 4, yLine - 6 }, { 4, yLine + 6 }, { 12, yLine } };
                HBRUSH hBrTri = CreateSolidBrush(RGB(0, 150, 255));
                HBRUSH hOldBrTri = (HBRUSH)SelectObject(hMemDC, hBrTri);
                HPEN hPenTri = CreatePen(PS_SOLID, 1, RGB(0, 150, 255));
                HPEN hOldPTri = (HPEN)SelectObject(hMemDC, hPenTri);
                Polygon(hMemDC, ptLeft, 3);

                // Right arrow indicator ►
                POINT ptRight[3] = { { width - 4, yLine - 6 }, { width - 4, yLine + 6 }, { width - 12, yLine } };
                Polygon(hMemDC, ptRight, 3);

                SelectObject(hMemDC, hOldBrTri);
                SelectObject(hMemDC, hOldPTri);
                DeleteObject(hBrTri);
                DeleteObject(hPenTri);
            }
        }

        // Draw Marquee / Rubber-band Selection Box
        if (m_isMarqueeSelecting)
        {
            RECT rcNorm;
            rcNorm.left   = (std::min)((LONG)m_rcMarquee.left, (LONG)m_rcMarquee.right);
            rcNorm.right  = (std::max)((LONG)m_rcMarquee.left, (LONG)m_rcMarquee.right);
            rcNorm.top    = (std::min)((LONG)m_rcMarquee.top, (LONG)m_rcMarquee.bottom);
            rcNorm.bottom = (std::max)((LONG)m_rcMarquee.top, (LONG)m_rcMarquee.bottom);

            // Clamp rcNorm to content list area [0, m_headerHeight, listW, rcList.bottom]
            if (rcNorm.top < m_headerHeight) rcNorm.top = m_headerHeight;
            if (rcNorm.bottom > rcList.bottom) rcNorm.bottom = rcList.bottom;
            if (rcNorm.left < 0) rcNorm.left = 0;
            if (rcNorm.right > listW) rcNorm.right = listW;

            int bw = rcNorm.right - rcNorm.left;
            int bh = rcNorm.bottom - rcNorm.top;
            if (bw > 2 && bh > 2)
            {
                HDC hBoxDC = CreateCompatibleDC(hMemDC);
                HBITMAP hBoxBmp = CreateCompatibleBitmap(hMemDC, bw, bh);
                HBITMAP hOldBB = (HBITMAP)SelectObject(hBoxDC, hBoxBmp);
                HBRUSH hbrBlue = CreateSolidBrush(RGB(0, 120, 215));
                RECT rcFullBox = { 0, 0, bw, bh };
                FillRect(hBoxDC, &rcFullBox, hbrBlue);
                DeleteObject(hbrBlue);

                BLENDFUNCTION bf = { AC_SRC_OVER, 0, 60, 0 };
                AlphaBlend(hMemDC, rcNorm.left, rcNorm.top, bw, bh, hBoxDC, 0, 0, bw, bh, bf);

                SelectObject(hBoxDC, hOldBB);
                DeleteObject(hBoxBmp);
                DeleteDC(hBoxDC);

                HPEN hPenMarquee = CreatePen(PS_SOLID, 1, RGB(0, 150, 255));
                HGDIOBJ oldP = SelectObject(hMemDC, hPenMarquee);
                HGDIOBJ oldB = SelectObject(hMemDC, GetStockObject(NULL_BRUSH));
                Rectangle(hMemDC, rcNorm.left, rcNorm.top, rcNorm.right, rcNorm.bottom);
                SelectObject(hMemDC, oldB);
                SelectObject(hMemDC, oldP);
                DeleteObject(hPenMarquee);
            }
        }

        // Draw Custom Fluent Scrollbars
        m_vScroll.Paint(hMemDC, bgCol);
        m_hScroll.Paint(hMemDC, bgCol);

        // Draw 1px card frame (left, right, bottom) enclosing list and scrollbar tray
        if (m_bDrawCardBorder)
        {
            COLORREF borderCol = RGB(55, 55, 55);
            HPEN hPenBorder = CreatePen(PS_SOLID, 1, borderCol);
            HPEN hOldPen = (HPEN)SelectObject(hMemDC, hPenBorder);

            // Left border
            MoveToEx(hMemDC, 0, 0, NULL);
            LineTo(hMemDC, 0, height);

            // Right border
            MoveToEx(hMemDC, width - 1, 0, NULL);
            LineTo(hMemDC, width - 1, height);

            // Bottom border
            MoveToEx(hMemDC, 0, height - 1, NULL);
            LineTo(hMemDC, width, height - 1);

            SelectObject(hMemDC, hOldPen);
            DeleteObject(hPenBorder);
        }

        // -------------------------------------------------------------
        BitBlt(hdc, 0, 0, width, height, hMemDC, 0, 0, SRCCOPY);

        SelectObject(hMemDC, hOldBmp);
        DeleteObject(hMemBmp);
        DeleteDC(hMemDC);

        EndPaint(m_hWnd, &ps);
        return 0;
    }

    case WM_TIMER:
    {
        if (wParam == CustomScrollBar::TIMER_ANIM_ID)
        {
            bool vRedraw = m_vScroll.OnTimer(m_hWnd);
            bool hRedraw = m_hScroll.OnTimer(m_hWnd);
            if (vRedraw || hRedraw)
            {
                m_scrollY = m_vScroll.GetPos();
                m_scrollX = m_hScroll.GetPos();
                Invalidate();
            }
            return 0;
        }
        else if (wParam == TIMER_AUTOSCROLL_ID)
        {
            if (!m_isMarqueeSelecting && !m_bIsItemDragging && m_dropTargetIndex < 0)
            {
                StopAutoScroll();
                return 0;
            }

            POINT ptCursor;
            GetCursorPos(&ptCursor);
            ScreenToClient(m_hWnd, &ptCursor);

            m_marqueeCurrentX = ptCursor.x;
            m_marqueeCurrentY = ptCursor.y;

            RECT rcList = GetListRect();
            const int EDGE_ZONE = 24;
            int maxScrollY = m_vScroll.GetMaxScrollPos();
            int maxScrollX = m_hScroll.GetMaxScrollPos();
            int listW = rcList.right - rcList.left;

            int scrollDeltaY = 0;
            if (ptCursor.y < m_headerHeight + EDGE_ZONE)
            {
                int dist = (m_headerHeight + EDGE_ZONE) - ptCursor.y;
                scrollDeltaY = -(1 + dist / 20);
            }
            else if (ptCursor.y > rcList.bottom - EDGE_ZONE)
            {
                int dist = ptCursor.y - (rcList.bottom - EDGE_ZONE);
                scrollDeltaY = (1 + dist / 20);
            }

            int scrollDeltaX = 0;
            if (m_hScroll.IsVisible())
            {
                if (ptCursor.x < EDGE_ZONE)
                {
                    int dist = EDGE_ZONE - ptCursor.x;
                    scrollDeltaX = -(8 + dist * 2);
                }
                else if (ptCursor.x > listW - EDGE_ZONE)
                {
                    int dist = ptCursor.x - (listW - EDGE_ZONE);
                    scrollDeltaX = (8 + dist * 2);
                }
            }

            if (scrollDeltaY != 0)
            {
                int oldY = m_scrollY;
                m_scrollY += scrollDeltaY;
                if (m_scrollY < 0) m_scrollY = 0;
                if (m_scrollY > maxScrollY) m_scrollY = maxScrollY;
                if (m_scrollY != oldY)
                {
                    m_vScroll.SetPos(m_scrollY);
                }
            }

            if (scrollDeltaX != 0)
            {
                int oldX = m_scrollX;
                m_scrollX += scrollDeltaX;
                if (m_scrollX < 0) m_scrollX = 0;
                if (m_scrollX > maxScrollX) m_scrollX = maxScrollX;
                if (m_scrollX != oldX)
                {
                    m_hScroll.SetPos(m_scrollX);
                }
            }

            if (m_isMarqueeSelecting)
            {
                UpdateMarqueeSelection(m_marqueeCurrentX, m_marqueeCurrentY);
                CheckAutoScroll(m_marqueeCurrentX, m_marqueeCurrentY);
            }
            else if (m_bIsItemDragging && m_bAllowRearrange)
            {
                int newDropIdx = GetDropIndexFromPoint(ptCursor);
                m_dropTargetIndex = newDropIdx;
                POINT ptScreen = ptCursor;
                ClientToScreen(m_hWnd, &ptScreen);
                FluentDragGhost::Move(ptScreen, true, L"Reorder");
                CheckAutoScroll(ptCursor.x, ptCursor.y);
                Invalidate();
            }
            else if (m_dropTargetIndex >= 0)
            {
                int newDropIdx = GetDropIndexFromPoint(ptCursor);
                m_dropTargetIndex = newDropIdx;
                CheckDragAutoScroll(ptCursor);
                Invalidate();
            }
            else
            {
                StopAutoScroll();
            }

            return 0;
        }

        else if (wParam == TIMER_COPY_FEEDBACK_ID)
        {
            KillTimer(m_hWnd, TIMER_COPY_FEEDBACK_ID);
            m_copiedRow = -1;
            m_copiedCol = -1;
            Invalidate();
            return 0;
        }
        break;
    }

    case WM_SIZE:
    {
        AutoFitLastColumn();
        UpdateScrollbars();
        Invalidate();
        return 0;
    }

    case WM_SETFONT:
    {
        Invalidate();
        return 0;
    }

    case WM_SETFOCUS:
    {
        m_hasFocus = true;
        Invalidate();

        NMHDR nmhdr     = { 0 };
        nmhdr.hwndFrom  = m_hWnd;
        nmhdr.idFrom    = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
        nmhdr.code      = NM_SETFOCUS;
        SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
        return 0;
    }

    case WM_KILLFOCUS:
    {
        if (m_isMarqueeSelecting)
        {
            m_isMarqueeSelecting = false;
            m_bPotentialDrag = false;
            StopAutoScroll();
            ReleaseCapture();
        }
        m_vScroll.OnLButtonUp({ 0, 0 }, m_hWnd);
        m_hScroll.OnLButtonUp({ 0, 0 }, m_hWnd);
        m_hasFocus = false;
        Invalidate();
        return 0;
    }

    case WM_MOUSEWHEEL:
    {
        short delta = (short)HIWORD(wParam);
        if (m_vScroll.OnMouseWheel(delta, 3, m_hWnd))
        {
            m_scrollY = m_vScroll.GetPos();
            Invalidate();
        }
        return 0;
    }

    case WM_NCHITTEST:
    {
        POINT pt = { (int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam) };
        ScreenToClient(m_hWnd, &pt);
        RECT rcClient;
        GetClientRect(m_hWnd, &rcClient);

        // If inside list row content area, guarantee client hit so clicks are never lost
        RECT rcList = GetListRect();
        if (pt.y >= m_headerHeight && pt.y < rcList.bottom && pt.x >= 0 && pt.x < rcList.right)
        {
            return HTCLIENT;
        }

        // Outer 6px boundary yields to parent splitters / resize borders
        if (pt.x >= rcClient.right - 6 || pt.y >= rcClient.bottom - 6 || pt.x <= 6)
        {
            return HTTRANSPARENT;
        }
        break;
    }

    case WM_SETCURSOR:
    {
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(m_hWnd, &pt);

        if (m_bHoverCopyBtn)
        {
            SetCursor(LoadCursor(NULL, IDC_HAND));
            return TRUE;
        }

        if (m_isCellInteractiveCallback && m_hoveredRow >= 0 && m_hoveredCol >= 0)
        {
            if (m_isCellInteractiveCallback(m_hoveredRow, m_hoveredCol, m_isCellInteractiveCallbackParam))
            {
                SetCursor(LoadCursor(NULL, IDC_HAND));
                return TRUE;
            }
        }

        int xAccum = GetGutterWidth() - m_scrollX;
        bool nearBoundary = false;
        if (m_columns.size() > 1)
        {
            for (size_t c = 0; c < m_columns.size() - 1; ++c)
            {
                if (m_columns[c].isHidden) continue;
                xAccum += m_columns[c].width;
                if (abs(pt.x - xAccum) <= 2) { nearBoundary = true; break; }
            }
        }

        if (m_isResizing || (nearBoundary && pt.y <= m_headerHeight && pt.x >= GetGutterWidth()))
        {
            SetCursor(LoadCursor(NULL, IDC_SIZEWE));
            return TRUE;
        }
        break;
    }

    case WM_LBUTTONDOWN:
    {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        POINT pt = { x, y };

        ::SetFocus(m_hWnd);

        if (m_vScroll.OnLButtonDown(pt, m_hWnd))
        {
            m_scrollY = m_vScroll.GetPos();
            Invalidate();
            return 0;
        }

        if (m_hScroll.OnLButtonDown(pt, m_hWnd))
        {
            m_scrollX = m_hScroll.GetPos();
            Invalidate();
            return 0;
        }

        RECT rcList = GetListRect();
        int listW = rcList.right - rcList.left;
        if (m_vScroll.IsVisible() && x >= listW && y > m_headerHeight)
        {
            return 0;
        }
        if ((m_hScroll.IsVisible() && y >= rcList.bottom) || y >= rcList.bottom)
        {
            return 0;
        }



        SetFocus();
        {
            NMHDR nmhdrFocus = { 0 };
            nmhdrFocus.hwndFrom = m_hWnd;
            nmhdrFocus.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
            nmhdrFocus.code     = NM_SETFOCUS;
            SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdrFocus.idFrom, (LPARAM)&nmhdrFocus);
        }

        if (y <= m_headerHeight)
        {
            // Check gutter master checkbox click
            if (m_bShowSelectionGutter && x < GetGutterWidth())
            {
                m_bPressedGutterHeader = true;
                SetCapture(m_hWnd);
                RECT rcGutterHdr = { 0, 0, GetGutterWidth(), m_headerHeight };
                InvalidateRect(m_hWnd, &rcGutterHdr, TRUE);
                return 0;
            }

            // Column resize hit-test
            int xAccum = GetGutterWidth() - m_scrollX;
            if (m_columns.size() > 1)
            {
                for (size_t c = 0; c < m_columns.size() - 1; ++c)
                {
                    if (m_columns[c].isHidden) continue;
                    xAccum += m_columns[c].width;
                    if (abs(x - xAccum) <= 2 && x >= GetGutterWidth())
                    {
                        m_isResizing     = true;
                        m_resizeColIndex = (int)c;
                        m_resizeStartX   = x;
                        m_resizeStartWidth = m_columns[c].width;
                        SetCapture(m_hWnd);
                        return 0;
                    }
                }
            }

            // If not resizing, it's a column header press!
            int xPos = GetGutterWidth() - m_scrollX;
            RECT rcClient;
            GetClientRect(m_hWnd, &rcClient);
            int cw = rcClient.right;
            int rightLimit = cw;

            // Find last visible column index
            int lastVisCol = -1;
            for (int i = (int)m_columns.size() - 1; i >= 0; --i)
            {
                if (!m_columns[i].isHidden) { lastVisCol = i; break; }
            }

            for (size_t c = 0; c < m_columns.size(); ++c)
            {
                if (m_columns[c].isHidden) continue;
                int colWidth = m_columns[c].width;
                int nextX = xPos + colWidth;
                if ((int)c == lastVisCol && m_bAutoFitLastColumn && nextX < rightLimit)
                {
                    nextX = rightLimit;
                }
                if (x >= xPos && x < nextX && x >= GetGutterWidth())
                {
                    bool isSeqNoCol = (c == 0 && (m_columns[c].title == L"#" || m_columns[c].title == L"No." || m_columns[c].title == L"No"));
                    m_pressedHeaderColIndex = (int)c;
                    m_pressedHeaderInDropdown = (!isSeqNoCol && (x >= nextX - 20));
                    SetCapture(m_hWnd);
                    RECT rcHeader = { 0, 0, cw, m_headerHeight };
                    InvalidateRect(m_hWnd, &rcHeader, TRUE);
                    break;
                }
                xPos = nextX;
            }
        }
        else
        {
            int clickedRow = m_scrollY + (y - m_headerHeight) / m_rowHeight;
            int itemCount = GetItemCount();
            bool bCtrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            bool bShift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

            int totalColsWidth = 0;
            for (const auto& col : m_columns)
            {
                if (!col.isHidden) totalColsWidth += col.width;
            }
            int rightOfCols = GetGutterWidth() - m_scrollX + totalColsWidth;
            int nameRightX = GetGutterWidth() - m_scrollX + GetPrimaryLeftSectionWidth();

            if (clickedRow >= 0 && clickedRow < itemCount && x < rightOfCols)
            {
                // Check if row checkbox in selection gutter was clicked
                if (m_bShowSelectionGutter && x < GetGutterWidth())
                {
                    m_pressedRow = clickedRow;
                    m_pressedCol = -1; // -1 denotes selection gutter
                    SetCapture(m_hWnd);
                    Invalidate();
                    return 0;
                }

                int xPos = GetGutterWidth() - m_scrollX;
                int clickedCol = -1;
                for (size_t c = 0; c < m_columns.size(); ++c)
                {
                    if (m_columns[c].isHidden) continue;
                    int colWidth = m_columns[c].width;
                    int nextX = xPos + colWidth;
                    if (x >= xPos && x < nextX)
                    {
                        clickedCol = (int)c;
                        break;
                    }
                    xPos = nextX;
                }

                // Check if Orientation column button or custom interactive cell was clicked
                bool isInteractiveCell = false;
                if (clickedCol >= 0)
                {
                    if (m_columns[clickedCol].title == L"Orientation")
                    {
                        isInteractiveCell = true;
                    }
                    else if (m_isCellInteractiveCallback && m_isCellInteractiveCallback(clickedRow, clickedCol, m_isCellInteractiveCallbackParam))
                    {
                        isInteractiveCell = true;
                    }
                }

                if (isInteractiveCell)
                {
                    m_pressedRow = clickedRow;
                    m_pressedCol = clickedCol;
                    SetCapture(m_hWnd);
                    Invalidate();
                    return 0;
                }

                // Check if inline copy button was clicked
                if (m_inlineCopyCol >= 0 && clickedCol == m_inlineCopyCol)
                {
                    RECT rcBtn;
                    rcBtn.right = xPos + m_columns[clickedCol].width - 4;
                    rcBtn.left = rcBtn.right - 20;
                    rcBtn.top = m_headerHeight + (clickedRow - m_scrollY) * m_rowHeight + (m_rowHeight - 18) / 2;
                    rcBtn.bottom = rcBtn.top + 18;

                    if (PtInRect(&rcBtn, pt))
                    {
                        std::wstring textToCopy = GetCellText(clickedRow, clickedCol);
                        if (textToCopy.rfind(L"● ", 0) == 0)
                        {
                            textToCopy = textToCopy.substr(2);
                        }
                        if (!textToCopy.empty() && OpenClipboard(m_hWnd))
                        {
                            EmptyClipboard();
                            size_t cch = textToCopy.size() + 1;
                            HGLOBAL hGlob = GlobalAlloc(GMEM_MOVEABLE, cch * sizeof(wchar_t));
                            if (hGlob)
                            {
                                wchar_t* pBuf = (wchar_t*)GlobalLock(hGlob);
                                if (pBuf)
                                {
                                    wcscpy_s(pBuf, cch, textToCopy.c_str());
                                    GlobalUnlock(hGlob);
                                    SetClipboardData(CF_UNICODETEXT, hGlob);
                                }
                                else
                                {
                                    GlobalFree(hGlob);
                                }
                            }
                            CloseClipboard();
                        }

                        m_copiedRow = clickedRow;
                        m_copiedCol = clickedCol;
                        m_copiedTick = GetTickCount64();
                        SetTimer(m_hWnd, TIMER_COPY_FEEDBACK_ID, 1200, NULL);
                        Invalidate();
                        return 0; // Handled, do not initiate dragging or selection change
                    }
                }

                // Directory Opus model:
                // If clicked within the Primary/Name section -> row selection / item reorder drag.
                // If clicked in the right section columns (and marquee is allowed) -> start Marquee selection.
                if (x < nameRightX || !m_bAllowMarquee)
                {
                    if (m_bAllowRearrange || m_bAllowTransferSource)
                    {
                        // Draggable list (Workspace or Stock Library)
                        m_bPotentialItemDrag = true;
                        m_bPotentialDrag = false;
                        m_ptDragStart = { x, y };
                        m_pendingClickedRow = clickedRow;
                        m_bPendingCtrl = bCtrl;
                        m_bPendingShift = bShift;
                        SetCapture(m_hWnd);
                    }
                    else if (!m_bAllowMarquee)
                    {
                        // Marquee disabled -> Direct single-click selection
                        m_selectedIndices.clear();
                        m_selectedOrder.clear();
                        m_selectedIndices.insert(clickedRow);
                        m_selectedOrder.push_back(clickedRow);
                        m_selectedIndex = clickedRow;
                        m_anchorRow = clickedRow;
                        Invalidate();

                        m_bPotentialItemDrag = false;
                        m_bPotentialDrag = false;
                        m_pendingClickedRow = clickedRow;

                        NMHDR nmhdr = { 0 };
                        nmhdr.hwndFrom = m_hWnd;
                        nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                        nmhdr.code     = NM_CLICK;
                        SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
                        return 0;
                    }
                    else
                    {
                        // Table with direct click selection
                        if (m_isMultiSelect)
                        {
                            if (bCtrl)
                            {
                                ToggleRowSelection(clickedRow);
                            }
                            else if (bShift)
                            {
                                int anchor = (m_anchorRow >= 0) ? m_anchorRow : 0;
                                int rStart = (std::min)(anchor, clickedRow);
                                int rEnd   = (std::max)(anchor, clickedRow);
                                m_selectedIndices.clear();
                                m_selectedOrder.clear();
                                for (int r = rStart; r <= rEnd; ++r)
                                {
                                    m_selectedIndices.insert(r);
                                    m_selectedOrder.push_back(r);
                                }
                                m_selectedIndex = clickedRow;
                                Invalidate();
                            }
                            else
                            {
                                m_selectedIndices.clear();
                                m_selectedOrder.clear();
                                m_selectedIndices.insert(clickedRow);
                                m_selectedOrder.push_back(clickedRow);
                                m_selectedIndex = clickedRow;
                                m_anchorRow = clickedRow;
                                Invalidate();
                            }
                        }
                        else
                        {
                            SetSelectedIndex(clickedRow);
                        }

                        m_bPotentialItemDrag = false;
                        m_bPotentialDrag = false;
                        m_pendingClickedRow = clickedRow;

                        NMHDR nmhdr = { 0 };
                        nmhdr.hwndFrom = m_hWnd;
                        nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                        nmhdr.code     = NM_CLICK;
                        SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
                        return 0;
                    }
                }
                else
                {
                    // Clicked in right columns when Marquee is enabled -> DOpus Marquee start
                    if (!bCtrl && !bShift)
                    {
                        ClearSelection();
                    }

                    NMHDR nmhdr = { 0 };
                    nmhdr.hwndFrom = m_hWnd;
                    nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                    nmhdr.code     = NM_CLICK;
                    SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);

                    m_bPotentialItemDrag = false;
                    m_bPotentialDrag = true;
                    m_ptDragStart = { x, y };
                    m_pendingClickedRow = -1;
                    m_bPendingCtrl = bCtrl;
                    m_bPendingShift = bShift;
                    SetCapture(m_hWnd);
                }
            }
            else
            {
                // Clicked on empty space (either below rows OR to the right of columns)
                if (!bCtrl && !bShift)
                {
                    ClearSelection();
                }

                NMHDR nmhdr = { 0 };
                nmhdr.hwndFrom = m_hWnd;
                nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmhdr.code     = NM_CLICK;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);

                if (m_bAllowMarquee)
                {
                    m_bPotentialItemDrag = false;
                    m_bPotentialDrag = true;
                    m_ptDragStart = { x, y };
                    m_pendingClickedRow = -1;
                    m_bPendingCtrl = bCtrl;
                    m_bPendingShift = bShift;
                    SetCapture(m_hWnd);
                }
            }
        }
        return 0;
    }

    case WM_LBUTTONDBLCLK:
    {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        RECT rcList = GetListRect();
        int listW = rcList.right - rcList.left;
        if (m_vScroll.IsVisible() && x >= listW) return 0;
        if ((m_hScroll.IsVisible() && y >= rcList.bottom) || y >= rcList.bottom) return 0;

        if (y > m_headerHeight)
        {
            int clickedRow = m_scrollY + (y - m_headerHeight) / m_rowHeight;
            if (clickedRow >= 0 && clickedRow < GetItemCount())
            {
                SetSelectedIndex(clickedRow);
                NMHDR nmhdr = { 0 };
                nmhdr.hwndFrom = m_hWnd;
                nmhdr.idFrom = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmhdr.code = NM_DBLCLK;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
            }
        }
        return 0;
    }

    case WM_MOUSEMOVE:
    {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        POINT pt = { x, y };

        if (m_vScroll.OnMouseMove(pt, m_hWnd))
        {
            m_scrollY = m_vScroll.GetPos();
            Invalidate();
        }
        if (m_hScroll.OnMouseMove(pt, m_hWnd))
        {
            m_scrollX = m_hScroll.GetPos();
            Invalidate();
        }



        RECT rcClient;
        GetClientRect(m_hWnd, &rcClient);
        int cw = rcClient.right;

        // 1. Check if CONSIST REARRANGEMENT has crossed the 4px threshold
        if (m_bAllowRearrange && m_bPotentialItemDrag && !m_bIsItemDragging)
        {
            if (abs(x - m_ptDragStart.x) > 4 || abs(y - m_ptDragStart.y) > 4)
            {
                if (m_pendingClickedRow >= 0 && m_pendingClickedRow < GetItemCount())
                {
                    if (m_selectedIndices.find(m_pendingClickedRow) == m_selectedIndices.end() && !m_bPendingCtrl && !m_bPendingShift)
                    {
                        m_selectedIndices.clear();
                        m_selectedOrder.clear();
                        m_selectedIndices.insert(m_pendingClickedRow);
                        m_selectedOrder.push_back(m_pendingClickedRow);
                        m_selectedIndex = m_pendingClickedRow;
                        m_anchorRow = m_pendingClickedRow;
                        Invalidate();

                        NMHDR nmhdr = { 0 };
                        nmhdr.hwndFrom = m_hWnd;
                        nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                        nmhdr.code     = NM_CLICK;
                        SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
                    }
                }

                m_bIsItemDragging = true;
                SetCursor(LoadCursor(NULL, IDC_SIZEALL));

                std::vector<DragGhostItem> ghostItems;
                std::vector<int> selList = GetSelectedIndices();
                for (int selIdx : selList)
                {
                    DragGhostItem item;
                    item.name = GetCellText(selIdx, 1);
                    std::wstring typeStr = GetCellText(selIdx, 2);
                    item.isEngine = (typeStr == L"Engine" || typeStr == L"Diesel" || typeStr == L"Electric" || typeStr == L"Steam" || typeStr == L"Control");
                    ghostItems.push_back(item);
                }

                POINT ptScreen = { x, y };
                ClientToScreen(m_hWnd, &ptScreen);
                FluentDragGhost::Show(GetParent(m_hWnd), ptScreen, ghostItems);
            }
        }

        if (m_bAllowRearrange && m_bIsItemDragging)
        {
            SetCursor(LoadCursor(NULL, IDC_SIZEALL));
            POINT ptScreen = { x, y };
            ClientToScreen(m_hWnd, &ptScreen);

            int newDropIdx = GetDropIndexFromPoint(pt);
            if (m_dropTargetIndex != newDropIdx)
            {
                m_dropTargetIndex = newDropIdx;
                InvalidateRect(m_hWnd, NULL, FALSE);
            }

            FluentDragGhost::Move(ptScreen, true, L"Reorder");
            CheckAutoScroll(x, y);

            // Forward drag hover notification to parent
            NMCELLCLICK nmcc = { 0 };
            nmcc.hdr.hwndFrom = m_hWnd;
            nmcc.hdr.idFrom = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
            nmcc.hdr.code = 3001; // Internal Drag Hover
            nmcc.itemIndex = ptScreen.x;
            nmcc.subItemIndex = ptScreen.y;
            SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmcc.hdr.idFrom, (LPARAM)&nmcc);
            return 0;
        }

        // 2. Check if STOCK TRANSFER GHOST DRAG has crossed the 4px threshold
        if (m_bAllowTransferSource && m_bPotentialItemDrag && !m_bIsItemDragging)
        {
            if (abs(x - m_ptDragStart.x) > 4 || abs(y - m_ptDragStart.y) > 4)
            {
                if (m_pendingClickedRow >= 0 && m_pendingClickedRow < GetItemCount())
                {
                    if (m_selectedIndices.find(m_pendingClickedRow) == m_selectedIndices.end() && !m_bPendingCtrl && !m_bPendingShift)
                    {
                        m_selectedIndices.clear();
                        m_selectedOrder.clear();
                        m_selectedIndices.insert(m_pendingClickedRow);
                        m_selectedOrder.push_back(m_pendingClickedRow);
                        m_selectedIndex = m_pendingClickedRow;
                        m_anchorRow = m_pendingClickedRow;
                        Invalidate();

                        NMHDR nmhdr = { 0 };
                        nmhdr.hwndFrom = m_hWnd;
                        nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                        nmhdr.code     = NM_CLICK;
                        SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
                    }
                }

                m_bIsItemDragging = true;

                std::vector<DragGhostItem> ghostItems;
                std::vector<int> selList = GetSelectedIndices();
                if (selList.empty() && m_selectedIndex >= 0)
                {
                    selList.push_back(m_selectedIndex);
                }
                for (int selIdx : selList)
                {
                    DragGhostItem item;
                    item.type = m_dragGhostType;
                    if (m_dragGhostType == GhostItemType::SoundFile)
                    {
                        item.name = GetCellText(selIdx, 0);
                        item.subtitle = GetCellText(selIdx, 1);
                        item.isEngine = false;
                    }
                    else
                    {
                        item.name = GetCellText(selIdx, 0);
                        std::wstring typeStr = GetCellText(selIdx, 1);
                        item.isEngine = (typeStr != L"Freight" && typeStr != L"Passenger" && typeStr != L"Tender");
                    }
                    ghostItems.push_back(item);
                }

                POINT ptScreen = { x, y };
                ClientToScreen(m_hWnd, &ptScreen);
                FluentDragGhost::Show(GetParent(m_hWnd), ptScreen, ghostItems);
            }
        }

        if (m_bAllowTransferSource && m_bIsItemDragging)
        {
            POINT ptScreen = { x, y };
            ClientToScreen(m_hWnd, &ptScreen);

            // Forward hover notification to parent to update drop line and detect drop target validity
            NMCELLCLICK nmcc = { 0 };
            nmcc.hdr.hwndFrom = m_hWnd;
            nmcc.hdr.idFrom = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
            nmcc.hdr.code = 3001; // Internal Drag Hover
            nmcc.itemIndex = ptScreen.x;
            nmcc.subItemIndex = ptScreen.y;
            LRESULT isOverValid = SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmcc.hdr.idFrom, (LPARAM)&nmcc);

            if (isOverValid)
            {
                SetCursor(LoadCursor(NULL, IDC_ARROW));
                FluentDragGhost::Move(ptScreen, true);
            }
            else
            {
                SetCursor(LoadCursor(NULL, IDC_NO));
                FluentDragGhost::Move(ptScreen, false);
            }
            return 0;
        }

        // 2. Check if MARQUEE DRAG has crossed the 4px threshold (STRICTLY when m_bAllowMarquee is true)
        if (m_bAllowMarquee && m_bPotentialDrag && !m_isMarqueeSelecting)
        {
            if (abs(x - m_ptDragStart.x) > 4 || abs(y - m_ptDragStart.y) > 4)
            {
                m_isMarqueeSelecting = true;
                m_ptMarqueeStart = m_ptDragStart;
                m_marqueeStartScrollY = m_scrollY;
                m_marqueeStartScrollX = m_scrollX;
                m_marqueeInitialSelection = m_selectedIndices;
                UpdateMarqueeSelection(x, y);
                CheckAutoScroll(x, y);
                return 0;
            }
        }

        if (m_bAllowMarquee && m_isMarqueeSelecting)
        {
            UpdateMarqueeSelection(x, y);
            CheckAutoScroll(x, y);
            return 0;
        }

        if (m_isResizing)
        {
            int delta = x - m_resizeStartX;
            int newW  = m_resizeStartWidth + delta;
            if (newW < 20) newW = 20;
            SetColumnWidth(m_resizeColIndex, newW);
            RECT rcParent;
            GetClientRect(GetParent(m_hWnd), &rcParent);
            SendMessageW(GetParent(m_hWnd), WM_SIZE, 0, MAKELPARAM(rcParent.right - rcParent.left, rcParent.bottom - rcParent.top));
        }
        else
        {
            // Hover tracking on header & cells
            int oldHover = m_hoverHeaderColIndex;
            int newHover = -1;

            int oldHoveredRow = m_hoveredRow;
            int oldHoveredCol = m_hoveredCol;

            if (y <= m_headerHeight)
            {
                m_hoveredRow = -1;
                m_hoveredCol = -1;

                int xAccum = GetGutterWidth() - m_scrollX;
                bool nearBoundary = false;
                if (m_columns.size() > 1)
                {
                    for (size_t c = 0; c < m_columns.size() - 1; ++c)
                    {
                        if (m_columns[c].isHidden) continue;
                        xAccum += m_columns[c].width;
                        if (abs(x - xAccum) <= 2 && x >= GetGutterWidth()) { nearBoundary = true; break; }
                    }
                }

                if (!nearBoundary && x >= GetGutterWidth())
                {
                    int xPos = GetGutterWidth() - m_scrollX;
                    RECT rcC; GetClientRect(m_hWnd, &rcC);
                    int rightLimit = rcC.right;

                    int lastVisCol = -1;
                    for (int i = (int)m_columns.size() - 1; i >= 0; --i)
                    {
                        if (!m_columns[i].isHidden) { lastVisCol = i; break; }
                    }

                    for (size_t c = 0; c < m_columns.size(); ++c)
                    {
                        if (m_columns[c].isHidden) continue;
                        int colWidth = m_columns[c].width;
                        int nextX = xPos + colWidth;
                        if ((int)c == lastVisCol && m_bAutoFitLastColumn && nextX < rightLimit)
                        {
                            nextX = rightLimit;
                        }
                        if (x >= xPos && x < nextX)
                        {
                            newHover = (int)c;
                            break;
                        }
                        xPos = nextX;
                    }
                }
            }
            else
            {
                m_hoverHeaderColIndex = -1;

                int totalColsW = 0;
                for (const auto& col : m_columns) totalColsW += col.width;
                int rightOfCols = GetGutterWidth() - m_scrollX + totalColsW;
                int nameRightX = GetGutterWidth() - m_scrollX + GetPrimaryLeftSectionWidth();

                int candidateRow = m_scrollY + (y - m_headerHeight) / m_rowHeight;
                int itemCount = GetItemCount();

                if (candidateRow >= 0 && candidateRow < itemCount)
                {
                    int xPos = GetGutterWidth() - m_scrollX;
                    m_hoveredCol = -1;
                    for (size_t c = 0; c < m_columns.size(); ++c)
                    {
                        if (m_columns[c].isHidden) continue;
                        int colWidth = m_columns[c].width;
                        int nextX = xPos + colWidth;
                        if (x >= xPos && x < nextX && x >= GetGutterWidth())
                        {
                            m_hoveredCol = (int)c;
                            break;
                        }
                        xPos = nextX;
                    }

                    // DOpus style hover activation:
                    // Hover row is ONLY activated if pointer is in the primary/Name column (left section),
                    // OR if hovering directly over interactive buttons (Orientation toggle or Inline copy button).
                    bool isInteractiveBtnHover = false;
                    if (m_hoveredCol >= 0)
                    {
                        if (m_columns[m_hoveredCol].title == L"Orientation" || m_hoveredCol == m_inlineCopyCol)
                        {
                            isInteractiveBtnHover = true;
                        }
                        else if (m_isCellInteractiveCallback && m_isCellInteractiveCallback(candidateRow, m_hoveredCol, m_isCellInteractiveCallbackParam))
                        {
                            isInteractiveBtnHover = true;
                        }
                    }

                    if (x < nameRightX || isInteractiveBtnHover || m_drawCellCallback != NULL)
                    {
                        m_hoveredRow = candidateRow;
                    }
                    else
                    {
                        m_hoveredRow = -1;
                    }
                }
                else
                {
                    m_hoveredRow = -1;
                    m_hoveredCol = -1;
                }
            }

            bool newGutterHdrHover = (y <= m_headerHeight && m_bShowSelectionGutter && x < GetGutterWidth());
            bool oldGutterHdrHover = m_bHoverGutterHeader;

            bool oldHoverCopyBtn = m_bHoverCopyBtn;
            bool newHoverCopyBtn = false;
            if (m_inlineCopyCol >= 0 && m_hoveredRow >= 0 && m_hoveredCol == m_inlineCopyCol)
            {
                int xPos = GetGutterWidth() - m_scrollX;
                for (int c = 0; c < m_inlineCopyCol; ++c) xPos += m_columns[c].width;
                int colWidth = m_columns[m_inlineCopyCol].width;
                RECT rcBtn;
                rcBtn.right = xPos + colWidth - 4;
                rcBtn.left = rcBtn.right - 20;
                rcBtn.top = m_headerHeight + (m_hoveredRow - m_scrollY) * m_rowHeight + (m_rowHeight - 18) / 2;
                rcBtn.bottom = rcBtn.top + 18;
                if (PtInRect(&rcBtn, pt))
                {
                    newHoverCopyBtn = true;
                }
            }

            bool oldDropdownHover = m_hoverHeaderInDropdown;
            bool newDropdownHover = false;
            if (newHover != -1)
            {
                int xPos = GetGutterWidth() - m_scrollX;
                for (int c = 0; c < newHover; ++c)
                {
                    xPos += m_columns[c].width;
                }
                int colWidth = m_columns[newHover].width;
                int colRight = xPos + colWidth;
                if (newHover == (int)m_columns.size() - 1 && m_bAutoFitLastColumn)
                {
                    RECT rcC; GetClientRect(m_hWnd, &rcC);
                    int rightLimit = rcC.right;
                    if (colRight < rightLimit) colRight = rightLimit;
                }
                bool isSeqNoCol = (newHover == 0 && (m_columns[0].title == L"#" || m_columns[0].title == L"No." || m_columns[0].title == L"No"));
                newDropdownHover = (!isSeqNoCol && (x >= colRight - 20));
            }

            if (newHover != oldHover || newDropdownHover != oldDropdownHover ||
                m_hoveredRow != oldHoveredRow || m_hoveredCol != oldHoveredCol ||
                newGutterHdrHover != oldGutterHdrHover || newHoverCopyBtn != oldHoverCopyBtn)
            {
                m_hoverHeaderColIndex = newHover;
                m_hoverHeaderInDropdown = newDropdownHover;
                m_bHoverGutterHeader = newGutterHdrHover;
                m_bHoverCopyBtn = newHoverCopyBtn;
                Invalidate();

                TRACKMOUSEEVENT tme = { sizeof(tme) };
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = m_hWnd;
                TrackMouseEvent(&tme);
            }
        }
        return 0;
    }

    case WM_MOUSELEAVE:
    {
        m_vScroll.OnMouseLeave(m_hWnd);
        m_hScroll.OnMouseLeave(m_hWnd);
        m_hoverHeaderColIndex = -1;
        m_pressedHeaderColIndex = -1;
        m_bHoverGutterHeader = false;
        m_bPressedGutterHeader = false;
        m_hoveredRow = -1;
        m_hoveredCol = -1;
        m_bHoverCopyBtn = false;
        Invalidate();
        return 0;
    }

    case WM_CAPTURECHANGED:
    {
        if ((HWND)lParam != m_hWnd)
        {
            if (m_isMarqueeSelecting)
            {
                m_isMarqueeSelecting = false;
                m_bPotentialDrag = false;
                m_marqueeInitialSelection.clear();
                StopAutoScroll();
                Invalidate();
            }
            if (m_bIsItemDragging)
            {
                m_bIsItemDragging = false;
                m_bPotentialItemDrag = false;
                m_dropTargetIndex = -1;
                StopAutoScroll();
                FluentDragGhost::Hide();
                Invalidate();
            }
        }
        break;
    }

    case WM_LBUTTONUP:
    {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        bool vUp = m_vScroll.OnLButtonUp(pt, m_hWnd);
        bool hUp = m_hScroll.OnLButtonUp(pt, m_hWnd);
        if (vUp || hUp)
        {
            Invalidate();
            return 0;
        }

        // 1. Finalize Item Drag & Drop if was dragging items
        if (m_bIsItemDragging)
        {
            m_bIsItemDragging = false;
            m_bPotentialItemDrag = false;
            StopAutoScroll();
            ReleaseCapture();
            SetCursor(LoadCursor(NULL, IDC_ARROW));
            FluentDragGhost::Hide();

            POINT ptScreen = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            ClientToScreen(m_hWnd, &ptScreen);

            NMCELLCLICK nmcc = { 0 };
            nmcc.hdr.hwndFrom = m_hWnd;
            nmcc.hdr.idFrom = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
            nmcc.hdr.code = 3002; // Internal Drag Drop Finalized
            nmcc.itemIndex = ptScreen.x;
            nmcc.subItemIndex = ptScreen.y;
            SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmcc.hdr.idFrom, (LPARAM)&nmcc);
            Invalidate();
            return 0;
        }

        // If candidate for item drag but released without moving past 4px -> Treat as regular click
        if (m_bPotentialItemDrag)
        {
            m_bPotentialItemDrag = false;
            ReleaseCapture();

            if (m_pendingClickedRow >= 0 && m_pendingClickedRow < GetItemCount())
            {
                if (m_isMultiSelect)
                {
                    if (m_bPendingCtrl)
                    {
                        ToggleRowSelection(m_pendingClickedRow);
                    }
                    else if (m_bPendingShift)
                    {
                        int anchor = (m_anchorRow >= 0) ? m_anchorRow : 0;
                        int rStart = (std::min)(anchor, m_pendingClickedRow);
                        int rEnd   = (std::max)(anchor, m_pendingClickedRow);
                        m_selectedIndices.clear();
                        m_selectedOrder.clear();
                        for (int r = rStart; r <= rEnd; ++r)
                        {
                            m_selectedIndices.insert(r);
                            m_selectedOrder.push_back(r);
                        }
                        m_selectedIndex = m_pendingClickedRow;
                        Invalidate();
                    }
                    else
                    {
                        m_selectedIndices.clear();
                        m_selectedOrder.clear();
                        m_selectedIndices.insert(m_pendingClickedRow);
                        m_selectedOrder.push_back(m_pendingClickedRow);
                        m_selectedIndex = m_pendingClickedRow;
                        m_anchorRow = m_pendingClickedRow;
                        Invalidate();
                    }
                }
                else
                {
                    SetSelectedIndex(m_pendingClickedRow);
                }

                NMHDR nmhdr = { 0 };
                nmhdr.hwndFrom = m_hWnd;
                nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmhdr.code     = NM_CLICK;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
            }
            return 0;
        }

        // 2. Finalize Marquee Selection if active
        if (m_isMarqueeSelecting)
        {
            m_isMarqueeSelecting = false;
            m_bPotentialDrag = false;
            m_marqueeInitialSelection.clear();
            StopAutoScroll();
            ReleaseCapture();
            Invalidate();
            NMHDR nmhdr = { 0 };
            nmhdr.hwndFrom = m_hWnd;
            nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
            nmhdr.code     = NM_CLICK;
            SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
            return 0;
        }

        // If candidate for marquee drag but released without moving past 4px -> Treat as regular click
        if (m_bPotentialDrag)
        {
            m_bPotentialDrag = false;
            ReleaseCapture();

            if (m_pendingClickedRow >= 0 && m_pendingClickedRow < GetItemCount())
            {
                if (m_isMultiSelect)
                {
                    if (m_bPendingCtrl)
                    {
                        ToggleRowSelection(m_pendingClickedRow);
                    }
                    else if (m_bPendingShift)
                    {
                        int anchor = (m_anchorRow >= 0) ? m_anchorRow : 0;
                        int rStart = (std::min)(anchor, m_pendingClickedRow);
                        int rEnd   = (std::max)(anchor, m_pendingClickedRow);
                        m_selectedIndices.clear();
                        m_selectedOrder.clear();
                        for (int r = rStart; r <= rEnd; ++r)
                        {
                            m_selectedIndices.insert(r);
                            m_selectedOrder.push_back(r);
                        }
                        m_selectedIndex = m_pendingClickedRow;
                        Invalidate();
                    }
                    else
                    {
                        m_selectedIndices.clear();
                        m_selectedOrder.clear();
                        m_selectedIndices.insert(m_pendingClickedRow);
                        m_selectedOrder.push_back(m_pendingClickedRow);
                        m_selectedIndex = m_pendingClickedRow;
                        m_anchorRow = m_pendingClickedRow;
                        Invalidate();
                    }
                }
                else
                {
                    SetSelectedIndex(m_pendingClickedRow);
                }

                NMHDR nmhdr = { 0 };
                nmhdr.hwndFrom = m_hWnd;
                nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmhdr.code     = NM_CLICK;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
            }
            else
            {
                // Clicked on empty space without dragging -> Clear selection
                if (m_isMultiSelect && !m_bPendingCtrl && !m_bPendingShift)
                {
                    ClearSelection();
                }
            }
            return 0;
        }

        if (m_isResizing)
        {
            m_isResizing = false;
            ReleaseCapture();
        }
        else if (m_bPressedGutterHeader)
        {
            m_bPressedGutterHeader = false;
            ReleaseCapture();

            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);

            if (x < GetGutterWidth() && y <= m_headerHeight)
            {
                int totalItems = GetItemCount();
                int checkedCount = GetCheckedCount();
                if (checkedCount == totalItems && totalItems > 0)
                {
                    SetAllItemsChecked(false);
                }
                else
                {
                    SetAllItemsChecked(true);
                }

                NMCELLCLICK nmcc = { 0 };
                nmcc.hdr.hwndFrom = m_hWnd;
                nmcc.hdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmcc.hdr.code     = NM_CELLCLICK;
                nmcc.itemIndex    = -1;
                nmcc.subItemIndex = -1;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmcc.hdr.idFrom, (LPARAM)&nmcc);
            }
            Invalidate();
            return 0;
        }
        else if (m_pressedHeaderColIndex != -1)
        {
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);

            RECT rcClient;
            GetClientRect(m_hWnd, &rcClient);
            int cw = rcClient.right;

            int xPos = GetGutterWidth() - m_scrollX;
            int targetCol = -1;
            bool targetInDropdown = false;
            int rightLimit = cw;
            if (y <= m_headerHeight)
            {
                int lastVisCol = -1;
                for (int i = (int)m_columns.size() - 1; i >= 0; --i)
                {
                    if (!m_columns[i].isHidden) { lastVisCol = i; break; }
                }

                for (size_t c = 0; c < m_columns.size(); ++c)
                {
                    if (m_columns[c].isHidden) continue;
                    int colWidth = m_columns[c].width;
                    int nextX = xPos + colWidth;
                    if ((int)c == lastVisCol && m_bAutoFitLastColumn && nextX < rightLimit)
                    {
                        nextX = rightLimit;
                    }
                    if (x >= xPos && x < nextX && x >= GetGutterWidth())
                    {
                        targetCol = (int)c;
                        targetInDropdown = (x >= nextX - 20);
                        break;
                    }
                    xPos = nextX;
                }
            }

            if (targetCol == m_pressedHeaderColIndex && targetCol >= 0 && targetCol < (int)m_columns.size())
            {
                if (m_pressedHeaderInDropdown && targetInDropdown)
                {
                    PostMessageW(GetParent(m_hWnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(m_hWnd), 2000 + targetCol), (LPARAM)m_hWnd);
                }
                else if (!m_pressedHeaderInDropdown && !targetInDropdown)
                {
                    if (!m_bAllowRearrange)
                    {
                        SortByColumn(m_pressedHeaderColIndex);
                    }
                }
            }

            m_pressedHeaderColIndex = -1;
            m_pressedHeaderInDropdown = false;
            ReleaseCapture();
            RECT rcHeader = { 0, 0, cw, m_headerHeight };
            InvalidateRect(m_hWnd, &rcHeader, TRUE);
        }
        else if (m_pressedRow != -1 && m_pressedCol == -1)
        {
            // Row checkbox in Selection Gutter clicked
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);

            int oldPressedRow = m_pressedRow;
            m_pressedRow = -1;
            m_pressedCol = -1;
            ReleaseCapture();
            Invalidate();

            if (y > m_headerHeight && x < GetGutterWidth())
            {
                int clickedRow = m_scrollY + (y - m_headerHeight) / m_rowHeight;
                if (clickedRow == oldPressedRow && clickedRow >= 0 && clickedRow < GetItemCount())
                {
                    bool bNowChecked = !IsItemChecked(clickedRow);
                    SetItemChecked(clickedRow, bNowChecked);

                    NMCELLCLICK nmcc = { 0 };
                    nmcc.hdr.hwndFrom = m_hWnd;
                    nmcc.hdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                    nmcc.hdr.code     = NM_CELLCLICK;
                    nmcc.itemIndex    = clickedRow;
                    nmcc.subItemIndex = -1;
                    SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmcc.hdr.idFrom, (LPARAM)&nmcc);
                }
            }
            return 0;
        }
        else if (m_pressedRow != -1 && m_pressedCol != -1)
        {
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);

            int oldPressedRow = m_pressedRow;
            int oldPressedCol = m_pressedCol;
            m_pressedRow = -1;
            m_pressedCol = -1;
            ReleaseCapture();
            Invalidate();

            RECT rcClient;
            GetClientRect(m_hWnd, &rcClient);
            int cw = rcClient.right;

            if (y > m_headerHeight)
            {
                int clickedRow = m_scrollY + (y - m_headerHeight) / m_rowHeight;
                if (clickedRow == oldPressedRow)
                {
                    int xPos = GetGutterWidth() - m_scrollX;
                    int clickedCol = -1;
                    for (size_t c = 0; c < m_columns.size(); ++c)
                    {
                        int colWidth = m_columns[c].width;
                        int nextX = xPos + colWidth;
                        if (x >= xPos && x < nextX && x >= GetGutterWidth())
                        {
                            clickedCol = (int)c;
                            break;
                        }
                        xPos = nextX;
                    }

                    if (clickedCol == oldPressedCol)
                    {
                        NMCELLCLICK nmcc = { 0 };
                        nmcc.hdr.hwndFrom = m_hWnd;
                        nmcc.hdr.idFrom = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                        nmcc.hdr.code = NM_CELLCLICK;
                        nmcc.itemIndex = clickedRow;
                        nmcc.subItemIndex = clickedCol;
                        SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmcc.hdr.idFrom, (LPARAM)&nmcc);
                    }
                }
            }
        }
        else
        {
            int y = GET_Y_LPARAM(lParam);
            if (y > m_headerHeight)
            {
                NMHDR nmhdr = { 0 };
                nmhdr.hwndFrom = m_hWnd;
                nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmhdr.code     = NM_CLICK;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
            }
        }
        return 0;
    }

    case WM_RBUTTONDOWN:
    {
        ::SetFocus(m_hWnd);
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        if (y > m_headerHeight)
        {
            int clickedRow = m_scrollY + (y - m_headerHeight) / m_rowHeight;
            if (clickedRow >= 0 && clickedRow < GetItemCount())
            {
                // If right-clicked row is not selected, select it
                if (m_selectedIndices.count(clickedRow) == 0)
                {
                    if (m_isMultiSelect)
                    {
                        m_selectedIndices.clear();
                        m_selectedIndices.insert(clickedRow);
                        m_selectedIndex = clickedRow;
                        m_anchorRow = clickedRow;
                        Invalidate();
                    }
                    else
                    {
                        SetSelectedIndex(clickedRow);
                    }
                }
            }
        }
        return 0;
    }

    case WM_RBUTTONUP:
    {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        if (y > m_headerHeight)
        {
            POINT ptScreen = { x, y };
            ClientToScreen(m_hWnd, &ptScreen);

            NMCELLCLICK nmcc = { 0 };
            nmcc.hdr.hwndFrom = m_hWnd;
            nmcc.hdr.idFrom = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
            nmcc.hdr.code = NM_RCELLCLICK;
            nmcc.itemIndex = ptScreen.x;
            nmcc.subItemIndex = ptScreen.y;
            SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmcc.hdr.idFrom, (LPARAM)&nmcc);
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_SYSKEYDOWN:
    {
        bool bAlt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (bAlt && (wParam == 'V' || wParam == 'v'))
        {
            SendMessageW(GetParent(m_hWnd), WM_SYSKEYDOWN, wParam, lParam);
            return 0;
        }
        break;
    }

    case WM_KEYDOWN:
    {
        bool bAlt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (bAlt && (wParam == 'V' || wParam == 'v'))
        {
            SendMessageW(GetParent(m_hWnd), WM_SYSKEYDOWN, wParam, lParam);
            return 0;
        }
        int itemCount = GetItemCount();
        int visRows   = GetVisibleRows();
        int idx       = m_selectedIndex;
        bool bCtrl    = (GetKeyState(VK_CONTROL) & 0x8000) != 0;

        if (bCtrl && (wParam == 'A' || wParam == 'a'))
        {
            if (m_isMultiSelect)
            {
                SelectAll();
                NMHDR nmhdr = { 0 };
                nmhdr.hwndFrom = m_hWnd;
                nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmhdr.code     = NM_CLICK;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
            }
            return 0;
        }

        // Forward shortcuts to parent (including F/f for Flip Unit and Delete)
        if (wParam == VK_DELETE || wParam == 'F' || wParam == 'f' || (bCtrl && (wParam == 'Z' || wParam == 'z' || wParam == 'Y' || wParam == 'y' || wParam == 'C' || wParam == 'c' || wParam == 'X' || wParam == 'x' || wParam == 'V' || wParam == 'v' || wParam == 'R' || wParam == 'r' || wParam == 'A' || wParam == 'a')))
        {
            SendMessageW(GetParent(m_hWnd), WM_KEYDOWN, wParam, lParam);
            return 0;
        }

        switch (wParam)
        {
        case VK_RETURN:
        {
            NMHDR nmhdr = { 0 };
            nmhdr.hwndFrom = m_hWnd;
            nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
            nmhdr.code     = NM_RETURN;
            SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
            break;
        }
        case VK_UP:     if (idx > 0) SetSelectedIndex(idx - 1); break;
        case VK_DOWN:   if (idx < itemCount - 1) SetSelectedIndex(idx + 1); break;
        case VK_PRIOR:  SetSelectedIndex((std::max)(0, idx - visRows)); break;
        case VK_NEXT:   SetSelectedIndex((std::min)(itemCount - 1, idx + visRows)); break;
        case VK_HOME:   SetSelectedIndex(0); break;
        case VK_END:    SetSelectedIndex(itemCount - 1); break;
        }
        return 0;
    }

    } // end switch

    return DefWindowProcW(m_hWnd, uMsg, wParam, lParam);
}

void CustomListControl::SortByColumn(int colIndex, bool toggleDirection)
{
    if (colIndex < 0 || colIndex >= (int)m_columns.size())
        return;

    if (m_isVirtual)
    {
        if (colIndex == m_sortColIndex)
        {
            if (toggleDirection) m_sortAscending = !m_sortAscending;
        }
        else
        {
            m_sortColIndex = colIndex;
            m_sortAscending = true;
        }
        RECT rcHeader = { 0, 0, GetListRect().right, m_headerHeight };
        InvalidateRect(m_hWnd, &rcHeader, TRUE);

        PostMessageW(GetParent(m_hWnd), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(m_hWnd), 1000 + colIndex), (LPARAM)m_hWnd);
        return;
    }

    if (colIndex == m_sortColIndex)
    {
        if (toggleDirection) m_sortAscending = !m_sortAscending;
    }
    else
    {
        m_sortColIndex = colIndex;
        m_sortAscending = true;
    }

    // Perform sort
    std::stable_sort(m_items.begin(), m_items.end(), [colIndex, this](const std::vector<std::wstring>& a, const std::vector<std::wstring>& b) {
        if (colIndex >= (int)a.size() || colIndex >= (int)b.size())
            return false;

        const std::wstring& valAStr = a[colIndex];
        const std::wstring& valBStr = b[colIndex];

        if (m_columns[colIndex].title == L"Units")
        {
            int valA = 0;
            int valB = 0;
            try { valA = std::stoi(valAStr); } catch (...) {}
            try { valB = std::stoi(valBStr); } catch (...) {}
            
            if (valA == valB) return false;
            return m_sortAscending ? (valA < valB) : (valA > valB);
        }
        else
        {
            int cmp = StrCmpLogicalW(valAStr.c_str(), valBStr.c_str());
            if (cmp == 0) return false;
            return m_sortAscending ? (cmp < 0) : (cmp > 0);
        }
    });

    Invalidate();
}

void CustomListControl::EnsureVisible(int index)
{
    int count = GetItemCount();
    if (index < 0 || index >= count) return;
    int visRows = GetVisibleRows();
    if (visRows <= 0) return;

    // Only scroll if the index is strictly OUTSIDE the visible viewport
    if (index < m_scrollY)
    {
        m_scrollY = index;
        UpdateScrollbars();
        Invalidate();
    }
    else if (index >= m_scrollY + visRows)
    {
        m_scrollY = index - visRows + 1;
        int maxPos = count - visRows;
        if (maxPos < 0) maxPos = 0;
        if (m_scrollY > maxPos) m_scrollY = maxPos;
        UpdateScrollbars();
        Invalidate();
    }
}

void CustomListControl::UpdateMarqueeSelection(int currentX, int currentY)
{
    m_marqueeCurrentX = currentX;
    m_marqueeCurrentY = currentY;

    RECT rcList = GetListRect();
    int listW = rcList.right - rcList.left;

    // Content-space coordinates
    int startWorldY = m_marqueeStartScrollY * m_rowHeight + (m_ptMarqueeStart.y - m_headerHeight);
    int currentWorldY = m_scrollY * m_rowHeight + (currentY - m_headerHeight);

    int topWorldY = (std::min)(startWorldY, currentWorldY);
    int bottomWorldY = (std::max)(startWorldY, currentWorldY);

    // Current screen coordinates for drawing marquee box
    int startScreenY = m_headerHeight + (startWorldY - m_scrollY * m_rowHeight);
    int startScreenX = m_ptMarqueeStart.x + (m_marqueeStartScrollX - m_scrollX);

    m_rcMarquee.left = startScreenX;
    m_rcMarquee.top = startScreenY;
    m_rcMarquee.right = currentX;
    m_rcMarquee.bottom = currentY;

    int itemCount = GetItemCount();
    bool bCtrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0 || m_bPendingCtrl;
    bool bShift = (GetKeyState(VK_SHIFT) & 0x8000) != 0 || m_bPendingShift;

    // Horizontal bounds of marquee box in screen coordinates
    int boxLeft = (std::min)(m_rcMarquee.left, m_rcMarquee.right);
    int boxRight = (std::max)(m_rcMarquee.left, m_rcMarquee.right);

    int nameLeft = GetGutterWidth() - m_scrollX;
    int nameRight = nameLeft + GetPrimaryLeftSectionWidth();

    bool intersectsNameHorizontally = (boxRight >= nameLeft && boxLeft <= nameRight);

    // Build the set of rows currently intersecting the rubber-band box
    std::unordered_set<int> boxIntersects;
    if (intersectsNameHorizontally)
    {
        for (int r = 0; r < itemCount; ++r)
        {
            int rowTopWorld = r * m_rowHeight;
            int rowBottomWorld = rowTopWorld + m_rowHeight;
            if (rowBottomWorld >= topWorldY && rowTopWorld <= bottomWorldY)
            {
                boxIntersects.insert(r);
            }
        }
    }

    m_selectedIndices.clear();
    m_selectedOrder.clear();

    if (bCtrl)
    {
        // Ctrl + Marquee: XOR Toggle Mode against initial selection snapshot
        // If row was initially selected and is in the marquee box -> Unselect (exclude)
        // If row was NOT initially selected and is in the marquee box -> Select (include)
        // If row is OUTSIDE the marquee box -> Retain its initial selection state
        for (int r = 0; r < itemCount; ++r)
        {
            bool wasInitiallySelected = (m_marqueeInitialSelection.count(r) > 0);
            bool isInBox = (boxIntersects.count(r) > 0);

            bool isNowSelected = wasInitiallySelected ^ isInBox; // XOR
            if (isNowSelected)
            {
                m_selectedIndices.insert(r);
                m_selectedOrder.push_back(r);
                m_selectedIndex = r;
            }
        }
        if (m_selectedIndices.empty())
        {
            m_selectedIndex = -1;
        }
    }
    else if (bShift)
    {
        // Shift + Marquee: Union additive mode (keep all initial, add anything in box)
        for (int r = 0; r < itemCount; ++r)
        {
            bool wasInitiallySelected = (m_marqueeInitialSelection.count(r) > 0);
            bool isInBox = (boxIntersects.count(r) > 0);

            if (wasInitiallySelected || isInBox)
            {
                m_selectedIndices.insert(r);
                m_selectedOrder.push_back(r);
                m_selectedIndex = r;
            }
        }
    }
    else
    {
        // Normal Marquee: Pure replacement (only select what is currently inside the box)
        for (int r = 0; r < itemCount; ++r)
        {
            if (boxIntersects.count(r) > 0)
            {
                m_selectedIndices.insert(r);
                m_selectedOrder.push_back(r);
                m_selectedIndex = r;
            }
        }
        if (m_selectedIndices.empty())
        {
            m_selectedIndex = -1;
        }
    }

    Invalidate();
}

void CustomListControl::CancelItemDrag()
{
    m_bIsItemDragging = false;
    m_bPotentialItemDrag = false;
    m_dropTargetIndex = -1;
    StopAutoScroll();
    FluentDragGhost::Hide();
    Invalidate();
}

int CustomListControl::GetItemIndexFromPoint(POINT ptClient) const
{
    if (ptClient.y <= m_headerHeight) return -1;
    RECT rcList = GetListRect();
    if (ptClient.y >= rcList.bottom) return -1;
    int row = m_scrollY + (ptClient.y - m_headerHeight) / m_rowHeight;
    if (row < 0 || row >= GetItemCount()) return -1;
    return row;
}

int CustomListControl::GetDropIndexFromPoint(POINT ptClient) const
{
    int dropIdx = m_scrollY + (ptClient.y - m_headerHeight + m_rowHeight / 2) / m_rowHeight;
    if (dropIdx < 0) dropIdx = 0;
    int total = GetItemCount();
    if (dropIdx > total) dropIdx = total;
    return dropIdx;
}

int CustomListControl::GetDropIndexFromScreenPoint(POINT ptScreen) const
{
    POINT pt = ptScreen;
    ScreenToClient(m_hWnd, &pt);
    return GetDropIndexFromPoint(pt);
}

void CustomListControl::CheckDragAutoScroll(POINT ptClient)
{
    if (ptClient.x == -1 && ptClient.y == -1)
    {
        StopAutoScroll();
        return;
    }

    RECT rcList = GetListRect();
    const int EDGE_ZONE = 24;

    bool needScrollV = false;
    int maxScrollY = m_vScroll.GetMaxScrollPos();
    if (ptClient.y < m_headerHeight + EDGE_ZONE && m_scrollY > 0)
    {
        needScrollV = true;
    }
    else if (ptClient.y > rcList.bottom - EDGE_ZONE && m_scrollY < maxScrollY)
    {
        needScrollV = true;
    }

    if (needScrollV)
    {
        if (!m_isAutoScrolling)
        {
            m_isAutoScrolling = true;
            SetTimer(m_hWnd, TIMER_AUTOSCROLL_ID, 25, NULL);
        }
    }
    else
    {
        StopAutoScroll();
    }
}

void CustomListControl::CheckAutoScroll(int currentX, int currentY)
{
    if (!m_isMarqueeSelecting && !m_bIsItemDragging)
    {
        StopAutoScroll();
        return;
    }

    RECT rcList = GetListRect();
    const int EDGE_ZONE = 24;

    bool needScrollV = false;
    bool needScrollH = false;

    int maxScrollY = m_vScroll.GetMaxScrollPos();
    if (currentY < m_headerHeight + EDGE_ZONE && m_scrollY > 0)
    {
        needScrollV = true;
    }
    else if (currentY > rcList.bottom - EDGE_ZONE && m_scrollY < maxScrollY)
    {
        needScrollV = true;
    }

    int maxScrollX = m_hScroll.GetMaxScrollPos();
    int listW = rcList.right - rcList.left;
    if (m_hScroll.IsVisible())
    {
        if (currentX < EDGE_ZONE && m_scrollX > 0)
        {
            needScrollH = true;
        }
        else if (currentX > listW - EDGE_ZONE && m_scrollX < maxScrollX)
        {
            needScrollH = true;
        }
    }

    if (needScrollV || needScrollH)
    {
        if (!m_isAutoScrolling)
        {
            m_isAutoScrolling = true;
            SetTimer(m_hWnd, TIMER_AUTOSCROLL_ID, 25, NULL);
        }
    }
    else
    {
        StopAutoScroll();
    }
}

void CustomListControl::StopAutoScroll()
{
    if (m_isAutoScrolling)
    {
        m_isAutoScrolling = false;
        KillTimer(m_hWnd, TIMER_AUTOSCROLL_ID);
    }
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Native Windows Explorer-Style Prefix Jump Navigation
// ---------------------------------------------------------------------------
void CustomListControl::JumpToNextByPrefix(wchar_t ch)
{
    int count = GetItemCount();
    if (count <= 0) return;

    wchar_t upperCh = (wchar_t)towupper(ch);
    int targetCol = 0;
    if (m_columns.size() > 1 && (m_columns[0].title == L"#" || m_columns[0].title == L"No." || m_columns[0].title == L"No"))
    {
        targetCol = 1;
    }

    int startRow = (m_selectedIndex >= 0) ? (m_selectedIndex + 1) : 0;
    for (int i = 0; i < count; ++i)
    {
        int row = (startRow + i) % count;
        std::wstring text = GetCellText(row, targetCol);
        size_t firstChar = text.find_first_not_of(L" \t\r\n");
        if (firstChar != std::wstring::npos)
        {
            if ((wchar_t)towupper(text[firstChar]) == upperCh)
            {
                SetSelectedIndex(row, true);
                EnsureVisible(row);
                NMHDR nmhdr = { 0 };
                nmhdr.hwndFrom = m_hWnd;
                nmhdr.idFrom   = (UINT_PTR)GetWindowLongPtrW(m_hWnd, GWLP_ID);
                nmhdr.code     = NM_CLICK;
                SendMessageW(GetParent(m_hWnd), WM_NOTIFY, nmhdr.idFrom, (LPARAM)&nmhdr);
                Invalidate();
                return;
            }
        }
    }
}
