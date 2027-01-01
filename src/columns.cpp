#include "precomp.h"
#include "columns.h"
#include "cwndproc.h"
#include "resource.h"
#include "skinart.h"

#define MAX_COLUMNS         16
#define CCH_MAXLAYOUT       200     // for the text that gets saved
#define CX_MAXCOLUMN        4000    // ditto, at 96 DPI
#define CX_HEADERMARGIN     6       // on both sides of the text, at 96 DPI
#define CX_SORTARROW        7       // should be odd, ditto

// Commands in the shortcut menu for the header.  The columns start at 1.
#define IDM_COLUMNFIRST     1
#define IDM_MORECOLUMNS     (IDM_COLUMNFIRST + MAX_COLUMNS)

typedef struct tagLISTCOLUMNS
{
    const COLUMNDEF *pcd;
    int     ccd;
    BOOL    rgfHidden[MAX_COLUMNS];
    int     rgcx[MAX_COLUMNS];      // widths of the hidden ones, from before that
    PFNLISTCOMPARE pfnCompare;      // may be NULL
    BOOL    fCanSort;
    int     iSort;                  // column, or -1
    BOOL    fDescending;
    LPCTSTR pszOption;
    TCHAR   szSaved[CCH_MAXLAYOUT]; // what the list has started with
} LISTCOLUMNS;

//
// The columns from left to right, with the hidden ones at the end.  The first
// one is always the title, because that has the check box and the icon.
//
typedef struct tagCOLUMNLAYOUT
{
    int     cVisible;
    int     rgiColumn[MAX_COLUMNS];
} COLUMNLAYOUT;

static LRESULT CALLBACK _ListProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR uIdSubclass, DWORD_PTR dwRefData);

static LISTCOLUMNS *_GetColumns(HWND hwndList)
{
    DWORD_PTR dwRefData = 0;
    GetWindowSubclass(hwndList, _ListProc, 0, &dwRefData);
    return (LISTCOLUMNS *)dwRefData;
}

//****************************************************************************
//
//  Layout
//

static void _GetDefaultLayout(const LISTCOLUMNS *plc, COLUMNLAYOUT *playout)
{
    int c = 0;
    for (int i = 0; i < plc->ccd; i++)
    {
        if (!plc->pcd[i].fHidden)
        {
            playout->rgiColumn[c++] = i;
        }
    }
    playout->cVisible = c;
    for (int i = 0; i < plc->ccd; i++)
    {
        if (plc->pcd[i].fHidden)
        {
            playout->rgiColumn[c++] = i;
        }
    }
}

static void _GetLayout(HWND hwndList, const LISTCOLUMNS *plc, COLUMNLAYOUT *playout)
{
    ListView_GetColumnOrderArray(hwndList, plc->ccd, playout->rgiColumn);

    playout->cVisible = 0;
    for (int i = 0; i < plc->ccd; i++)
    {
        if (!plc->rgfHidden[i])
        {
            playout->cVisible++;
        }
    }
}

static void _SetLayout(HWND hwndList, LISTCOLUMNS *plc, const COLUMNLAYOUT *playout,
                       BOOL fResetWidths)
{
    SetWindowRedraw(hwndList, FALSE);

    for (int i = 0; i < plc->ccd; i++)
    {
        int iColumn = playout->rgiColumn[i];
        int cxDefault = ScaleX(plc->pcd[iColumn].cx);
        BOOL fHide = (i >= playout->cVisible);

        if (fHide)
        {
            if (!plc->rgfHidden[iColumn])
            {
                plc->rgfHidden[iColumn] = TRUE;
                plc->rgcx[iColumn] = ListView_GetColumnWidth(hwndList, iColumn);
                ListView_SetColumnWidth(hwndList, iColumn, 0);
            }
            if (fResetWidths)
            {
                plc->rgcx[iColumn] = cxDefault;
            }
        }
        else if (plc->rgfHidden[iColumn] || fResetWidths)
        {
            // It may have been dragged to nothing before it was hidden
            BOOL fDefault = fResetWidths || plc->rgcx[iColumn] == 0;
            plc->rgfHidden[iColumn] = FALSE;
            ListView_SetColumnWidth(hwndList, iColumn, fDefault ? cxDefault : plc->rgcx[iColumn]);
        }
    }
    ListView_SetColumnOrderArray(hwndList, plc->ccd, playout->rgiColumn);

    SetWindowRedraw(hwndList, TRUE);
    InvalidateRect(hwndList, NULL, TRUE);
}

// uCode is one of the LCN_* values
static void _NotifyParent(HWND hwndList, UINT uCode)
{
    NMHDR nmh;
    nmh.hwndFrom = hwndList;
    nmh.idFrom   = GetDlgCtrlID(hwndList);
    nmh.code     = uCode;
    SendMessage(GetParent(hwndList), WM_NOTIFY, nmh.idFrom, (LPARAM)&nmh);
}

static void _ChangeLayout(HWND hwndList, LISTCOLUMNS *plc, const COLUMNLAYOUT *playout,
                          BOOL fResetWidths)
{
    _SetLayout(hwndList, plc, playout, fResetWidths);
    _NotifyParent(hwndList, LCN_CHANGED);
}

//****************************************************************************
//
//  Saving
//
//  The text has the columns from left to right, each one with its width at 96 DPI.
//  The ones that are hidden come last, with a minus sign:
//
//      0=270,2=80,1=90,-3=200
//

static void _FormatLayout(HWND hwndList, const LISTCOLUMNS *plc, LPTSTR pszText, int cchText)
{
    COLUMNLAYOUT layout;
    _GetLayout(hwndList, plc, &layout);
    pszText[0] = TEXT('\0');
    for (int i = 0; i < plc->ccd; i++)
    {
        int iColumn = layout.rgiColumn[i];
        BOOL fHidden = plc->rgfHidden[iColumn];
        int cx = fHidden ? plc->rgcx[iColumn] : ListView_GetColumnWidth(hwndList, iColumn);

        TCHAR szColumn[40];
        wnsprintf(szColumn, ARRAYSIZE(szColumn), TEXT("%s%d=%d"), (i > 0) ? TEXT(",") : TEXT(""),
                  fHidden ? -iColumn : iColumn, UnscaleX(cx));
        StrCatBuff(pszText, szColumn, cchText);
    }
}

// returns:
//      FALSE if this isn't about exactly these columns.  A newer version can have other
//      ones.  prgcx gets 0 for the columns that should have their usual width.
static BOOL _ParseLayout(LPCTSTR pszText, int ccd, COLUMNLAYOUT *playout, int *prgcx)
{
    BOOL rgfFound[MAX_COLUMNS] = { 0 };
    playout->cVisible = 0;
    for (int i = 0; i < ccd; i++)
    {
        int iColumn;
        int cx;
        LPCTSTR pszWidth = StrChr(pszText, TEXT('='));
        if (!pszWidth || !StrToIntEx(pszText, STIF_DEFAULT, &iColumn) ||
            !StrToIntEx(pszWidth + 1, STIF_DEFAULT, &cx) || iColumn <= -ccd || iColumn >= ccd)
        {
            return FALSE;
        }

        // The title is always the first one, and the hidden ones are at the end
        BOOL fHidden = (iColumn < 0);
        iColumn = abs(iColumn);
        if (rgfFound[iColumn] || (i == 0) != (iColumn == 0) || (!fHidden && playout->cVisible != i))
        {
            return FALSE;
        }
        rgfFound[iColumn] = TRUE;
        playout->rgiColumn[i] = iColumn;
        playout->cVisible += !fHidden;
        prgcx[iColumn] = (cx > 0 && cx <= CX_MAXCOLUMN) ? ScaleX(cx) : 0;

        pszText = StrChr(pszWidth, TEXT(','));
        if (!pszText)
        {
            return i == ccd - 1;
        }
        pszText++;
    }
    return FALSE;
}

static void _LoadLayout(HWND hwndList, LISTCOLUMNS *plc)
{
    COLUMNLAYOUT layout;
    int rgcx[MAX_COLUMNS] = { 0 };
    TCHAR szText[CCH_MAXLAYOUT];
    UserOption_ReadText(plc->pszOption, szText, ARRAYSIZE(szText));
    if (!_ParseLayout(szText, plc->ccd, &layout, rgcx))
    {
        ZeroMemory(rgcx, sizeof(rgcx));
        _GetDefaultLayout(plc, &layout);
    }
    _SetLayout(hwndList, plc, &layout, FALSE);

    for (int i = 0; i < plc->ccd; i++)
    {
        if (rgcx[i] > 0 && plc->rgfHidden[i])
        {
            plc->rgcx[i] = rgcx[i];
        }
        else if (rgcx[i] > 0)
        {
            ListView_SetColumnWidth(hwndList, i, rgcx[i]);
        }
    }
    _FormatLayout(hwndList, plc, plc->szSaved, ARRAYSIZE(plc->szSaved));
}

// Nothing gets saved for somebody who hasn't changed anything, he gets whatever a newer
// version has
static void _SaveLayout(HWND hwndList, LISTCOLUMNS *plc)
{
    TCHAR szText[CCH_MAXLAYOUT];
    _FormatLayout(hwndList, plc, szText, ARRAYSIZE(szText));
    if (StrCmp(szText, plc->szSaved) != 0)
    {
        // Failure is nonfatal, the columns are just the old ones the next time
        UserOption_WriteText(plc->pszOption, szText);
        StrCpyN(plc->szSaved, szText, ARRAYSIZE(plc->szSaved));
    }
}

static void _RemoveAt(COLUMNLAYOUT *playout, int ccd, int i)
{
    MoveMemory(&playout->rgiColumn[i], &playout->rgiColumn[i + 1],
               (ccd - i - 1) * sizeof(playout->rgiColumn[0]));
}

static void _InsertAt(COLUMNLAYOUT *playout, int ccd, int i, int iColumn)
{
    MoveMemory(&playout->rgiColumn[i + 1], &playout->rgiColumn[i],
               (ccd - i - 1) * sizeof(playout->rgiColumn[0]));
    playout->rgiColumn[i] = iColumn;
}

static int _FindColumn(const COLUMNLAYOUT *playout, int iColumn)
{
    int i = 0;
    while (playout->rgiColumn[i] != iColumn)
    {
        i++;
    }
    return i;
}

static void _ToggleColumn(HWND hwndList, LISTCOLUMNS *plc, int iColumn)
{
    COLUMNLAYOUT layout;
    _GetLayout(hwndList, plc, &layout);
    _RemoveAt(&layout, plc->ccd, _FindColumn(&layout, iColumn));

    if (plc->rgfHidden[iColumn])
    {
        // Back to where it was, as far as the user has left the others alone
        int i = 1;
        while (i < layout.cVisible && layout.rgiColumn[i] < iColumn)
        {
            i++;
        }
        _InsertAt(&layout, plc->ccd, i, iColumn);
        layout.cVisible++;
    }
    else
    {
        layout.rgiColumn[plc->ccd - 1] = iColumn;
        layout.cVisible--;
    }
    _ChangeLayout(hwndList, plc, &layout, FALSE);
}

//****************************************************************************
//
//  Sorting
//

static int _CompareItems(HWND hwndList, const LISTCOLUMNS *plc, int iItem1, int iItem2, int iColumn,
                         BOOL fDescending)
{
    int iRet;
    if (!plc->pfnCompare || !plc->pfnCompare(ListView_GetParam(hwndList, iItem1),
                                             ListView_GetParam(hwndList, iItem2), iColumn, &iRet))
    {
        TCHAR szText1[260];
        TCHAR szText2[260];
        ListView_GetItemText(hwndList, iItem1, iColumn, szText1, ARRAYSIZE(szText1));
        ListView_GetItemText(hwndList, iItem2, iColumn, szText2, ARRAYSIZE(szText2));

        // The ones with nothing to say stay at the end, in both directions
        if (!szText1[0] || !szText2[0])
        {
            return (szText1[0] == TEXT('\0')) - (szText2[0] == TEXT('\0'));
        }

        // This knows that version 1.10 is newer than 1.9
        iRet = StrCmpLogicalW(szText1, szText2);
    }
    return fDescending ? -iRet : iRet;
}

typedef struct tagSORTINFO
{
    HWND    hwndList;
    const LISTCOLUMNS *plc;
} SORTINFO;

// n.b. lParam1 and lParam2 are indexes, this is for ListView_SortItemsEx
static int CALLBACK _SortProc(LPARAM lParam1, LPARAM lParam2, LPARAM lParamSort)
{
    const SORTINFO *psi = (const SORTINFO *)lParamSort;
    int iItem1 = (int)lParam1;
    int iItem2 = (int)lParam2;
    int iRet = _CompareItems(psi->hwndList, psi->plc, iItem1, iItem2, psi->plc->iSort, psi->plc->fDescending);
    if (iRet == 0 && psi->plc->iSort != 0)
    {
        iRet = _CompareItems(psi->hwndList, psi->plc, iItem1, iItem2, 0, FALSE);
    }
    return iRet ? iRet : iItem1 - iItem2;
}

static void _UpdateArrows(HWND hwndList, const LISTCOLUMNS *plc)
{
    HWND hwndHeader = ListView_GetHeader(hwndList);
    for (int i = 0; i < plc->ccd; i++)
    {
        HDITEM hdi = { 0 };
        hdi.mask = HDI_FORMAT;
        Header_GetItem(hwndHeader, i, &hdi);
        int fmt = hdi.fmt & ~(HDF_SORTUP | HDF_SORTDOWN);
        if (i == plc->iSort)
        {
            fmt |= plc->fDescending ? HDF_SORTDOWN : HDF_SORTUP;
        }
        if (fmt != hdi.fmt)
        {
            hdi.fmt = fmt;
            Header_SetItem(hwndHeader, i, &hdi);
        }
    }
}

void ListColumns_EnableSort(HWND hwndList, PFNLISTCOMPARE pfnCompare)
{
    LISTCOLUMNS *plc = _GetColumns(hwndList);
    if (plc)
    {
        HWND hwndHeader = ListView_GetHeader(hwndList);
        SetWindowLongPtr(hwndHeader, GWL_STYLE, GetWindowStyle(hwndHeader) | HDS_BUTTONS);
        plc->pfnCompare = pfnCompare;
        plc->fCanSort = TRUE;
    }
}

void ListColumns_SetSortColumn(HWND hwndList, int iColumn)
{
    LISTCOLUMNS *plc = _GetColumns(hwndList);
    if (plc)
    {
        plc->iSort = iColumn;
        plc->fDescending = (iColumn >= 0 && plc->pcd[iColumn].fDescending);
        _UpdateArrows(hwndList, plc);
    }
}

void ListColumns_Sort(HWND hwndList)
{
    const LISTCOLUMNS *plc = _GetColumns(hwndList);
    if (plc && plc->iSort >= 0)
    {
        SORTINFO si = { hwndList, plc };
        ListView_SortItemsEx(hwndList, _SortProc, (LPARAM)&si);
    }
}

static void _OnHeaderClick(HWND hwndList, LISTCOLUMNS *plc, int iColumn)
{
    if (plc->fCanSort)
    {
        if (iColumn == plc->iSort)
        {
            plc->fDescending = !plc->fDescending;
            _UpdateArrows(hwndList, plc);
        }
        else
        {
            ListColumns_SetSortColumn(hwndList, iColumn);
        }
        ListColumns_Sort(hwndList);

        // That is what somebody wants to see who has sorted it
        ListView_EnsureVisible(hwndList, 0, FALSE);
        InvalidateRect(hwndList, NULL, TRUE);
        _NotifyParent(hwndList, LCN_SORTED);
    }
}

//****************************************************************************
//
//  Choose Columns
//

class CColumnsDialog : public CImpDlgProc
{
public:
    CColumnsDialog(HWND hwndList, LISTCOLUMNS *plc);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _Fill(const COLUMNLAYOUT *playout);
    void _SetRow(int iItem, int iColumn, BOOL fVisible);
    void _MoveRow(int dItem);
    void _UpdateButtons();
    void _EnableButton(UINT id, BOOL fEnable);
    void _Save();

    HWND        _hwndColumns;       // the list in the dialog
    HWND        _hwndList;          // the one that it is about
    LISTCOLUMNS *_plc;
    BOOL        _fResetWidths;
};

CColumnsDialog::CColumnsDialog(HWND hwndList, LISTCOLUMNS *plc) : _hwndColumns(NULL),
                               _hwndList(hwndList), _plc(plc), _fResetWidths(FALSE)
{
}

void CColumnsDialog::_OnInitDialog()
{
    // The Queue view has two lists, the captions of their panes tell them apart
    TCHAR szPane[80];
    if (GetWindowText(GetParent(_hwndList), szPane, ARRAYSIZE(szPane)) > 0)
    {
        TCHAR szFormat[80];
        TCHAR szText[160];
        LoadString(g_hinst, IDS_COLUMNSCAPTION, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, szPane);
        SetWindowText(_hwnd, szText);
    }

    _hwndColumns = GetDlgItem(_hwnd, IDC_COLUMNS);
    ListView_SetExtendedListViewStyle(_hwndColumns, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT |
                                                    LVS_EX_DOUBLEBUFFER);
    RECT rc;
    GetClientRect(_hwndColumns, &rc);
    LVCOLUMN lvc = { 0 };
    lvc.mask = LVCF_WIDTH;
    lvc.cx   = rc.right - GetSystemMetrics(SM_CXVSCROLL);
    ListView_InsertColumn(_hwndColumns, 0, &lvc);

    COLUMNLAYOUT layout;
    _GetLayout(_hwndList, _plc, &layout);
    _Fill(&layout);
}

// n.b. the title is not in here, there is nothing to choose about it
void CColumnsDialog::_Fill(const COLUMNLAYOUT *playout)
{
    ListView_DeleteAllItems(_hwndColumns);
    for (int i = 1; i < _plc->ccd; i++)
    {
        LPCTSTR pszEmpty = TEXT("");
        ListView_AddRow(_hwndColumns, i - 1, 0, 0, &pszEmpty, 1);
        _SetRow(i - 1, playout->rgiColumn[i], i < playout->cVisible);
    }
    ListView_SetItemState(_hwndColumns, 0, LVIS_SELECTED | LVIS_FOCUSED,
                          LVIS_SELECTED | LVIS_FOCUSED);
    _UpdateButtons();
}

void CColumnsDialog::_SetRow(int iItem, int iColumn, BOOL fVisible)
{
    TCHAR szTitle[80];
    LoadString(g_hinst, _plc->pcd[iColumn].ids, szTitle, ARRAYSIZE(szTitle));

    LVITEM lvi = { 0 };
    lvi.mask    = LVIF_TEXT | LVIF_PARAM;
    lvi.iItem   = iItem;
    lvi.pszText = szTitle;
    lvi.lParam  = iColumn;
    ListView_SetItem(_hwndColumns, &lvi);
    ListView_SetCheckState(_hwndColumns, iItem, fVisible);
}

// Swaps the selected row with the one above (-1) or below (1)
void CColumnsDialog::_MoveRow(int dItem)
{
    int iFrom = ListView_GetNextItem(_hwndColumns, -1, LVNI_SELECTED);
    int iTo = iFrom + dItem;
    if (iFrom >= 0 && iTo >= 0 && iTo < _plc->ccd - 1)
    {
        int iColumnFrom = (int)ListView_GetParam(_hwndColumns, iFrom);
        int iColumnTo = (int)ListView_GetParam(_hwndColumns, iTo);
        BOOL fFrom = ListView_IsChecked(_hwndColumns, iFrom);
        BOOL fTo = ListView_IsChecked(_hwndColumns, iTo);
        _SetRow(iFrom, iColumnTo, fTo);
        _SetRow(iTo, iColumnFrom, fFrom);

        ListView_SetItemState(_hwndColumns, iTo, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(_hwndColumns, iTo, FALSE);
    }
}

void CColumnsDialog::_EnableButton(UINT id, BOOL fEnable)
{
    HWND hwndButton = GetDlgItem(_hwnd, id);

    // A disabled window can't have the focus, and won't give it back either
    if (!fEnable && GetFocus() == hwndButton)
    {
        SendMessage(_hwnd, WM_NEXTDLGCTL, (WPARAM)_hwndColumns, TRUE);
    }
    EnableWindow(hwndButton, fEnable);
}

void CColumnsDialog::_UpdateButtons()
{
    int iItem = ListView_GetNextItem(_hwndColumns, -1, LVNI_SELECTED);
    _EnableButton(IDC_COLUMNUP, iItem > 0);
    _EnableButton(IDC_COLUMNDOWN, iItem >= 0 && iItem < _plc->ccd - 2);
}

void CColumnsDialog::_Save()
{
    COLUMNLAYOUT layout;
    int c = 0;
    layout.rgiColumn[c++] = 0;

    for (int iPass = 0; iPass < 2; iPass++)
    {
        BOOL fVisible = (iPass == 0);
        for (int i = 0; i < _plc->ccd - 1; i++)
        {
            if (ListView_IsChecked(_hwndColumns, i) == fVisible)
            {
                layout.rgiColumn[c++] = (int)ListView_GetParam(_hwndColumns, i);
            }
        }
        if (fVisible)
        {
            layout.cVisible = c;
        }
    }
    _ChangeLayout(_hwndList, _plc, &layout, _fResetWidths);
}

INT_PTR CColumnsDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_COLUMNUP:
            _MoveRow(-1);
            break;

        case IDC_COLUMNDOWN:
            _MoveRow(1);
            break;

        case IDC_RESETCOLUMNS:
            {
                COLUMNLAYOUT layout;
                _GetDefaultLayout(_plc, &layout);
                _Fill(&layout);
                _fResetWidths = TRUE;
            }
            break;

        case IDOK:
            _Save();
            EndDialog(hwnd, IDOK);
            break;

        case IDCANCEL:
            EndDialog(hwnd, IDCANCEL);
            break;
        }
        return TRUE;

    case WM_NOTIFY:
        // n.b. the list sends some of these before _OnInitDialog
        if (_hwndColumns && ((LPNMHDR)lParam)->hwndFrom == _hwndColumns &&
            ((LPNMHDR)lParam)->code == LVN_ITEMCHANGED)
        {
            _UpdateButtons();
        }
        break;

    default:
        break;
    }

    return FALSE;
}

void ListColumns_Choose(HWND hwndList)
{
    LISTCOLUMNS *plc = _GetColumns(hwndList);
    if (plc)
    {
        CColumnsDialog dlg(hwndList, plc);
        dlg.DoModal(GetAncestor(hwndList, GA_ROOT), IDD_COLUMNS);
    }
}

//****************************************************************************
//
//  Header
//

static void _ShowHeaderMenu(HWND hwndList, LISTCOLUMNS *plc, POINT pt)
{
    HMENU hmenu = CreatePopupMenu();
    if (!hmenu)
    {
        return;
    }

    TCHAR szText[80];
    for (int i = 0; i < plc->ccd; i++)
    {
        LoadString(g_hinst, plc->pcd[i].ids, szText, ARRAYSIZE(szText));
        AppendMenu(hmenu, MF_STRING | (plc->rgfHidden[i] ? MF_UNCHECKED : MF_CHECKED) |
                          ((i == 0) ? MF_GRAYED : MF_ENABLED),
                   IDM_COLUMNFIRST + i, szText);
    }
    AppendMenu(hmenu, MF_SEPARATOR, 0, NULL);
    LoadString(g_hinst, IDS_MORECOLUMNS, szText, ARRAYSIZE(szText));
    AppendMenu(hmenu, MF_STRING, IDM_MORECOLUMNS, szText);

    // The frame doesn't know these commands, so it doesn't get to see them
    int idCmd = TrackPopupMenu(hmenu, TPM_LEFTALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                               pt.x, pt.y, 0, GetAncestor(hwndList, GA_ROOT), NULL);
    DestroyMenu(hmenu);

    if (idCmd == IDM_MORECOLUMNS)
    {
        ListColumns_Choose(hwndList);
    }
    else if (idCmd >= IDM_COLUMNFIRST)
    {
        _ToggleColumn(hwndList, plc, idCmd - IDM_COLUMNFIRST);
    }
}

// returns:
//      TRUE to keep the header from doing what it is about to do
static BOOL _OnHeaderNotify(HWND hwndList, LISTCOLUMNS *plc, const NMHEADER *pnmh)
{
    switch (pnmh->hdr.code)
    {
    case HDN_ITEMCHANGING:
        // The edge of a hidden column can still be dragged and double clicked,
        // and CTRL+PLUS changes the width of all columns
        return plc->rgfHidden[pnmh->iItem] && (pnmh->pitem->mask & HDI_WIDTH) &&
               pnmh->pitem->cxy != 0;

    case HDN_BEGINTRACK:
        return plc->rgfHidden[pnmh->iItem];

    case HDN_ITEMCLICK:
        if (pnmh->iButton == 0)
        {
            _OnHeaderClick(hwndList, plc, pnmh->iItem);
        }
        break;

    case HDN_ENDDRAG:
        if (pnmh->iItem == 0)
        {
            return TRUE;    // the title stays where it is
        }
        if ((pnmh->pitem->mask & HDI_ORDER) && pnmh->pitem->iOrder >= 0)
        {
            // Not in front of the title, and not behind the hidden ones
            COLUMNLAYOUT layout;
            _GetLayout(hwndList, plc, &layout);
            int iTo = min(max(pnmh->pitem->iOrder, 1), layout.cVisible - 1);
            _RemoveAt(&layout, plc->ccd, _FindColumn(&layout, pnmh->iItem));
            _InsertAt(&layout, plc->ccd, iTo, pnmh->iItem);
            _ChangeLayout(hwndList, plc, &layout, FALSE);
            return TRUE;
        }
        break;

    default:
        break;
    }
    return FALSE;
}

// Right behind the text, or in front of it if that is on the right.  prc is the cell
// without its margins, and becomes the part that is left for the text.
static void _DrawSortArrow(HDC hdc, LPCTSTR pszText, int fmt, RECT *prc)
{
    int cx = ScaleX(CX_SORTARROW) | 1;
    int cy = cx / 2 + 1;
    int cxGap = ScaleX(CX_HEADERMARGIN);
    SIZE siz = { 0 };
    GetTextExtentPoint32(hdc, pszText, lstrlen(pszText), &siz);

    int x;
    if ((fmt & HDF_JUSTIFYMASK) == HDF_RIGHT)
    {
        x = max(prc->right - siz.cx - cxGap - cx, prc->left);
        prc->left = min(x + cx + cxGap, prc->right);
    }
    else
    {
        x = max(min(prc->left + siz.cx + cxGap, prc->right - cx), prc->left);
        prc->right = max(x - cxGap, prc->left);
    }

    // One line after the other, a polygon isn't symmetric when it is this small
    int y = (prc->top + prc->bottom - cy) / 2;
    SetDCBrushColor(hdc, g_skin.GetColor(SKC_HEADERTEXT));
    for (int i = 0; i < cy; i++)
    {
        int yLine = y + ((fmt & HDF_SORTUP) ? i : cy - 1 - i);
        RECT rc = { x + cx / 2 - i, yLine, x + cx / 2 + i + 1, yLine + 1 };
        FillRect(hdc, &rc, GetStockBrush(DC_BRUSH));
    }
}

//***   _DrawHeader
// NOTES
//  Only for a skin that has a picture for it.  The header has an item for every column,
//  and the part behind the last one is up to us too.
static LRESULT _DrawHeader(const NMCUSTOMDRAW *pnmcd)
{
    HWND hwndHeader = pnmcd->hdr.hwndFrom;
    HDC hdc = pnmcd->hdc;
    RECT rc = pnmcd->rc;

    switch (pnmcd->dwDrawStage)
    {
    case CDDS_PREPAINT:
        return CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;

    case CDDS_ITEMPREPAINT:
        {
            TCHAR szText[80];
            HDITEM hdi = { 0 };
            hdi.mask       = HDI_TEXT | HDI_FORMAT;
            hdi.pszText    = szText;
            hdi.cchTextMax = ARRAYSIZE(szText);
            szText[0] = TEXT('\0');
            Header_GetItem(hwndHeader, (int)pnmcd->dwItemSpec, &hdi);

            g_skin.DrawStrip(hdc, (pnmcd->uItemState & CDIS_SELECTED) ? SKS_HEADERPRESSED :
                                  (pnmcd->uItemState & CDIS_HOT) ? SKS_HEADERHOVER : SKS_HEADER, &rc);

            InflateRect(&rc, -ScaleX(CX_HEADERMARGIN), 0);
            HFONT hfontOld = SelectFont(hdc, GetWindowFont(hwndHeader));
            COLORREF clrOld = SetTextColor(hdc, g_skin.GetColor(SKC_HEADERTEXT));
            int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
            if (hdi.fmt & (HDF_SORTUP | HDF_SORTDOWN))
            {
                _DrawSortArrow(hdc, szText, hdi.fmt, &rc);
            }
            DrawText(hdc, szText, -1, &rc,
                     (((hdi.fmt & HDF_JUSTIFYMASK) == HDF_RIGHT) ? DT_RIGHT : DT_LEFT) |
                     DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            SetBkMode(hdc, iBkModeOld);
            SetTextColor(hdc, clrOld);
            SelectFont(hdc, hfontOld);
        }
        return CDRF_SKIPDEFAULT;

    case CDDS_POSTPAINT:
        {
            // The columns can be in any order, and hidden ones have no width
            int xEnd = 0;
            for (int i = Header_GetItemCount(hwndHeader) - 1; i >= 0; i--)
            {
                RECT rcItem;
                if (Header_GetItemRect(hwndHeader, i, &rcItem))
                {
                    xEnd = max(xEnd, rcItem.right);
                }
            }
            GetClientRect(hwndHeader, &rc);
            rc.left = xEnd;
            if (rc.left < rc.right)
            {
                g_skin.DrawStrip(hdc, SKS_HEADER, &rc);
            }
        }
        return CDRF_DODEFAULT;

    default:
        return CDRF_DODEFAULT;
    }
}

// The list knows the system colors by itself, but not the ones of a skin
static void _UpdateColors(HWND hwndList)
{
    ListView_SetBkColor(hwndList, g_skin.GetColor(SKC_LIST));
    ListView_SetTextBkColor(hwndList, g_skin.GetColor(SKC_LIST));
    ListView_SetTextColor(hwndList, g_skin.GetColor(SKC_LISTTEXT));
}

static LRESULT CALLBACK _SkinProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR uIdSubclass, DWORD_PTR)
{
    switch (uMsg)
    {
    case WM_NOTIFY:
        if (((LPNMHDR)lParam)->code == NM_CUSTOMDRAW && g_skin.HasGroup(SKG_HEADER) &&
            ((LPNMHDR)lParam)->hwndFrom == ListView_GetHeader(hwnd))
        {
            return _DrawHeader((const NMCUSTOMDRAW *)lParam);
        }
        break;

    case WM_SYSCOLORCHANGE:
        {
            LRESULT lres = DefSubclassProc(hwnd, uMsg, wParam, lParam);
            _UpdateColors(hwnd);
            InvalidateRect(hwnd, NULL, TRUE);
            return lres;
        }

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, _SkinProc, uIdSubclass);
        break;

    default:
        break;
    }
    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

void ListColumns_AttachSkin(HWND hwndList)
{
    // Failure is nonfatal
    SetWindowSubclass(hwndList, _SkinProc, 0, 0);
    _UpdateColors(hwndList);
}

static LRESULT CALLBACK _ListProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                  UINT_PTR uIdSubclass, DWORD_PTR dwRefData)
{
    LISTCOLUMNS *plc = (LISTCOLUMNS *)dwRefData;

    switch (uMsg)
    {
    case WM_NOTIFY:
        // n.b. a custom draw message isn't a NMHEADER
        if (((LPNMHDR)lParam)->hwndFrom == ListView_GetHeader(hwnd) &&
            ((LPNMHDR)lParam)->code != NM_CUSTOMDRAW &&
            _OnHeaderNotify(hwnd, plc, (const NMHEADER *)lParam))
        {
            return TRUE;
        }
        break;

    case WM_CONTEXTMENU:
        {
            // This comes from the header, and -1, -1 is for the keyboard
            POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            RECT rc;
            GetWindowRect(ListView_GetHeader(hwnd), &rc);
            if ((pt.x != -1 || pt.y != -1) && PtInRect(&rc, pt))
            {
                _ShowHeaderMenu(hwnd, plc, pt);
                return 0;
            }
        }
        break;

    case WM_DESTROY:
        _SaveLayout(hwnd, plc);
        break;

    case WM_ENDSESSION:
        // Nobody gets WM_DESTROY when the user logs off
        if (wParam)
        {
            _SaveLayout(hwnd, plc);
        }
        break;

    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, _ListProc, uIdSubclass);
        LocalFree(plc);
        break;

    default:
        break;
    }

    return DefSubclassProc(hwnd, uMsg, wParam, lParam);
}

void ListColumns_Attach(HWND hwndList, const COLUMNDEF *pcd, int ccd, LPCTSTR pszOption)
{
    ASSERT(ccd <= MAX_COLUMNS);

    // Failure is nonfatal, the list just keeps all of its columns
    LISTCOLUMNS *plc = (LISTCOLUMNS *)LocalAlloc(LPTR, sizeof(LISTCOLUMNS));
    if (plc)
    {
        plc->pcd = pcd;
        plc->ccd = ccd;
        plc->iSort = -1;
        plc->pszOption = pszOption;
        if (SetWindowSubclass(hwndList, _ListProc, 0, (DWORD_PTR)plc))
        {
            // Nothing happens if somebody clicks them, see ListColumns_EnableSort
            HWND hwndHeader = ListView_GetHeader(hwndList);
            SetWindowLongPtr(hwndHeader, GWL_STYLE, GetWindowStyle(hwndHeader) & ~HDS_BUTTONS);

            _LoadLayout(hwndList, plc);
            ListColumns_AttachSkin(hwndList);
        }
        else
        {
            LocalFree(plc);
        }
    }
}
