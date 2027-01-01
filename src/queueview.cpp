#include "precomp.h"
#include "views.h"
#include "queue.h"
#include "resource.h"
#include "columns.h"

#define ICOL_PROGRESS       3       // index into c_rgcdQueue

static const COLUMNDEF c_rgcdQueue[] =
{
    { IDS_COL_TITLE,        270,    LVCFMT_LEFT },
    { IDS_COL_VERSION,      60,     LVCFMT_LEFT },
    { IDS_COL_AUTHOR,       110,    LVCFMT_LEFT },
    { IDS_COL_PROGRESS,     110,    LVCFMT_LEFT },
    { IDS_COL_STATUS,       110,    LVCFMT_LEFT },
};

static const COLUMNDEF c_rgcdFinished[] =
{
    { IDS_COL_TITLE,        270,    LVCFMT_LEFT },
    { IDS_COL_VERSION,      60,     LVCFMT_LEFT },
    { IDS_COL_AUTHOR,       110,    LVCFMT_LEFT },
    { IDS_COL_RESULT,       220,    LVCFMT_LEFT },
};

//****************************************************************************
//
//  CDetailsDialog
//

class CDetailsDialog : public CImpDlgProc
{
public:
    CDetailsDialog(const QUEUEITEM *pqi) : _pqi(pqi) { }

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    const QUEUEITEM *_pqi;          // only good for WM_INITDIALOG
};

INT_PTR CDetailsDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            TCHAR szResult[128];
            HWND hwndText = GetDlgItem(hwnd, IDC_DETAILSTEXT);
            LoadString(g_hinst, _pqi->idsError ? _pqi->idsError : IDS_RESULT_COMPLETED,
                       szResult, ARRAYSIZE(szResult));
            SetDlgItemText(hwnd, IDC_DETAILSMOD, _pqi->pmod->pszTitle);
            SetDlgItemText(hwnd, IDC_DETAILSRESULT, szResult);
            SetWindowFont(hwndText, g_hfontCode, FALSE);
            Edit_LimitText(hwndText, 0);
            SetWindowText(hwndText, _pqi->pszDetails);

            // The edit would select all of it
            SetFocus(GetDlgItem(hwnd, IDCANCEL));
        }
        return FALSE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hwnd, IDCANCEL);
        }
        return TRUE;

    default:
        break;
    }
    return FALSE;
}

void ShowQueueDetails(HWND hwnd, const QUEUEITEM *pqi)
{
    if (pqi->pszDetails)
    {
        CDetailsDialog dlg(pqi);
        dlg.DoModal(GetAncestor(hwnd, GA_ROOT), IDD_DETAILS);
    }
    else if (pqi->idsError)
    {
        TCHAR szReason[128];
        LoadString(g_hinst, pqi->idsError, szReason, ARRAYSIZE(szReason));
        ShowMessage(hwnd, IDS_NOTINSTALLED, szReason);
    }
}

//****************************************************************************
//
//  CQueueView
//

CQueueView::CQueueView() : CSplitView(TEXT("Queue"), 0, 230), _hwndQueue(NULL), _hwndFinished(NULL),
                           _hwndProgress(NULL), _fLoading(FALSE)
{
}

BOOL CQueueView::v_OnCreate()
{
    if (!_paneQueue.Create(_hwnd, IDS_QUEUE, 0) ||
        !_paneFinished.Create(_hwnd, IDS_FINISHED, 0))
    {
        return FALSE;
    }

    _hwndQueue = CreateReportView(_paneQueue.GetWindow(), IDC_LIST, LVS_EX_CHECKBOXES,
                                  c_rgcdQueue, ARRAYSIZE(c_rgcdQueue), SZ_OPTQUEUECOLUMNS);
    _hwndFinished = CreateReportView(_paneFinished.GetWindow(), IDC_FINISHEDLIST, 0,
                                     c_rgcdFinished, ARRAYSIZE(c_rgcdFinished), SZ_OPTDONECOLUMNS);
    if (!_hwndQueue || !_hwndFinished)
    {
        return FALSE;
    }
    ListView_SetImageList(_hwndQueue, g_himlSmall, LVSIL_SMALL);
    ListView_SetImageList(_hwndFinished, g_himlSmall, LVSIL_SMALL);

    // n.b. not for the other one, that is the order in which the mods get installed
    ListColumns_EnableSort(_hwndFinished, NULL);

    //
    // The progress bar sits on top of the list.  It is disabled so that clicks
    // go to the item below it.
    //
    SetWindowLongPtr(_hwndQueue, GWL_STYLE, GetWindowStyle(_hwndQueue) | WS_CLIPCHILDREN);
    _hwndProgress = CreateControl(PROGRESS_CLASS, WS_DISABLED, 0, _hwndQueue, 0);
    if (!_hwndProgress)
    {
        return FALSE;
    }

    Progress_UpdateColor(_hwndProgress);

    _paneQueue.SetChild(_hwndQueue);
    _paneFinished.SetChild(_hwndFinished);
    _rghwndPane[SP_TOP]    = _paneQueue.GetWindow();
    _rghwndPane[SP_BOTTOM] = _paneFinished.GetWindow();

    OnQueueChanged();
    return TRUE;
}

LRESULT CQueueView::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_SYSCOLORCHANGE)
    {
        Progress_UpdateColor(_hwndProgress);
    }
    return CSplitView::v_WndProc(hwnd, uMsg, wParam, lParam);
}

void CQueueView::_AddQueueRow(int iItem)
{
    const QUEUEITEM *pqi = g_queue.GetItem(iItem);

    TCHAR szState[40];
    TCHAR szPercent[16];
    LoadString(g_hinst, g_queue.GetStateString(iItem), szState, ARRAYSIZE(szState));

    BOOL fStarted = (iItem < g_queue.GetStartedCount());

    // Only the item in progress has a percentage.  The text is for screen
    // readers, the progress bar covers it.
    szPercent[0] = TEXT('\0');
    if (iItem == 0 && fStarted)
    {
        wnsprintf(szPercent, ARRAYSIZE(szPercent), TEXT("%d%%"), pqi->iPercent);
    }

    const LPCTSTR rgpsz[] =
    {
        pqi->pmod->pszTitle, pqi->pmod->pszVersion, pqi->pmod->pszAuthor, szPercent, szState
    };
    ListView_AddRow(_hwndQueue, iItem, II_MOD, (LPARAM)pqi->pmod, rgpsz, ARRAYSIZE(rgpsz));

    // The check box is for Start, so items that have been started don't need it
    if (fStarted)
    {
        ListView_ShowCheckBox(_hwndQueue, iItem, FALSE);
    }
    else
    {
        ListView_SetCheckState(_hwndQueue, iItem, pqi->fChecked);
    }
}

void CQueueView::_AddFinishedRow(int iItem)
{
    const QUEUEITEM *pqi = g_queue.GetFinishedItem(iItem);

    TCHAR szResult[80];
    LoadString(g_hinst, pqi->idsError ? pqi->idsError : IDS_RESULT_COMPLETED,
               szResult, ARRAYSIZE(szResult));

    const LPCTSTR rgpsz[] =
    {
        pqi->pmod->pszTitle, pqi->pmod->pszVersion, pqi->pmod->pszAuthor, szResult
    };
    ListView_AddRow(_hwndFinished, iItem, II_MOD, (LPARAM)pqi, rgpsz, ARRAYSIZE(rgpsz));
}

void CQueueView::OnQueueChanged()
{
    LISTSELECTION ls;
    _fLoading = TRUE;

    ListView_BeginFill(_hwndQueue, &ls);
    for (int i = 0; i < g_queue.GetCount(); i++)
    {
        _AddQueueRow(i);
    }
    ListView_EndFill(_hwndQueue, &ls);

    ListView_BeginFill(_hwndFinished, &ls);
    for (int i = 0; i < g_queue.GetFinishedCount(); i++)
    {
        _AddFinishedRow(i);
    }
    ListColumns_Sort(_hwndFinished);
    ListView_EndFill(_hwndFinished, &ls);

    _fLoading = FALSE;

    if (g_queue.GetStartedCount() > 0)
    {
        SendMessage(_hwndProgress, PBM_SETPOS, g_queue.GetItem(0)->iPercent, 0);
    }
    _PositionProgress();
}

void CQueueView::OnQueueProgress()
{
    int iPercent = g_queue.GetItem(0)->iPercent;

    TCHAR szPercent[16];
    wnsprintf(szPercent, ARRAYSIZE(szPercent), TEXT("%d%%"), iPercent);
    ListView_SetItemText(_hwndQueue, 0, ICOL_PROGRESS, szPercent);

    SendMessage(_hwndProgress, PBM_SETPOS, iPercent, 0);
}

// Puts the progress bar over the progress column of the first item
void CQueueView::_PositionProgress()
{
    BOOL fShow = FALSE;

    if (g_queue.GetStartedCount() > 0)
    {
        RECT rc;
        RECT rcHeader;
        ListView_GetSubItemRect(_hwndQueue, 0, ICOL_PROGRESS, LVIR_BOUNDS, &rc);
        GetClientRect(ListView_GetHeader(_hwndQueue), &rcHeader);

        // The item may be scrolled out of view
        fShow = (rc.top >= rcHeader.bottom);

        InflateRect(&rc, -ScaleX(3), -ScaleX(2));
        SetWindowRect(_hwndProgress, &rc);
    }

    ShowWindow(_hwndProgress, fShow ? SW_SHOWNA : SW_HIDE);
}

// returns:
//      index of the selected item, or -1 if there is none
int CQueueView::_GetSelection(HWND hwndList)
{
    return ListView_GetNextItem(hwndList, -1, LVNI_SELECTED);
}

// returns:
//      index for g_queue.GetFinishedItem, or -1.  The list can have another order.
int CQueueView::_GetSelectedFinished()
{
    int iItem = _GetSelection(_hwndFinished);
    if (iItem >= 0)
    {
        LPARAM lParam = ListView_GetParam(_hwndFinished, iItem);
        for (int i = g_queue.GetFinishedCount() - 1; i >= 0; i--)
        {
            if ((LPARAM)g_queue.GetFinishedItem(i) == lParam)
            {
                return i;
            }
        }
    }
    return -1;
}

void CQueueView::v_GetStatusText(LPTSTR pszText, int cchText)
{
    TCHAR szFormat[80];
    LoadString(g_hinst, IDS_STATUS_QUEUE, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(pszText, cchText, szFormat, g_queue.GetCount(), g_queue.GetFinishedCount());
}

void CQueueView::v_SetFocus()
{
    SetFocus(_hwndQueue);
}

HWND CQueueView::v_GetList()
{
    return (GetFocus() == _hwndFinished) ? _hwndFinished : _hwndQueue;
}

BOOL CQueueView::v_IsCommandEnabled(UINT idCmd)
{
    switch (idCmd)
    {
    case IDM_QUEUE_MOVEUP:
        return g_queue.CanMove(_GetSelection(_hwndQueue), -1);

    case IDM_QUEUE_MOVEDOWN:
        return g_queue.CanMove(_GetSelection(_hwndQueue), 1);

    case IDM_QUEUE_REMOVE:
        return _GetSelection(_hwndQueue) >= 0;

    case IDM_QUEUE_RETRY:
        return g_queue.CanRetry(_GetSelectedFinished());

    case IDM_QUEUE_DETAILS:
        {
            const QUEUEITEM *pqi = g_queue.GetFinishedItem(_GetSelectedFinished());
            return pqi && (pqi->pszDetails || pqi->idsError);
        }

    case IDM_QUEUE_CLEAR:
        return g_queue.GetFinishedCount() > 0;

    default:
        return FALSE;
    }
}

BOOL CQueueView::v_OnCommand(UINT idCmd)
{
    switch (idCmd)
    {
    case IDM_QUEUE_MOVEUP:
        g_queue.Move(_GetSelection(_hwndQueue), -1);
        return TRUE;

    case IDM_QUEUE_MOVEDOWN:
        g_queue.Move(_GetSelection(_hwndQueue), 1);
        return TRUE;

    case IDM_QUEUE_REMOVE:
        g_queue.Remove(_GetSelection(_hwndQueue));
        return TRUE;

    case IDM_QUEUE_RETRY:
        g_queue.Retry(_GetSelectedFinished());
        return TRUE;

    case IDM_QUEUE_DETAILS:
        ShowQueueDetails(_hwnd, g_queue.GetFinishedItem(_GetSelectedFinished()));
        return TRUE;

    case IDM_QUEUE_CLEAR:
        g_queue.ClearFinished();
        return TRUE;

    default:
        return FALSE;
    }
}

// The commands that need an item are disabled if there is none, so the empty
// space has the same menu
BOOL CQueueView::v_OnContextMenu(HWND hwndFrom, POINT pt)
{
    if (hwndFrom != _hwndQueue && hwndFrom != _hwndFinished)
    {
        return FALSE;
    }

    UINT idMenu = (hwndFrom == _hwndQueue) ? IDR_QUEUEMENU : IDR_FINISHEDMENU;
    ListView_GetContextItem(hwndFrom, &pt);
    ShowContextMenu(_hwnd, LoadMenu(g_hinst, MAKEINTRESOURCE(idMenu)), pt);
    return TRUE;
}

LRESULT CQueueView::v_OnNotify(LPNMHDR pnmh)
{
    if (_fLoading)
    {
        return 0;
    }

    switch (pnmh->code)
    {
    case LVN_ENDSCROLL:
    case HDN_ITEMCHANGED:       // n.b. the list passes these on from its header
    case LCN_CHANGED:
        _PositionProgress();
        break;

    case NM_CUSTOMDRAW:
        if (pnmh->hwndFrom == _hwndQueue || pnmh->hwndFrom == _hwndFinished)
        {
            return ListView_DrawBackground((LPNMLVCUSTOMDRAW)pnmh);
        }
        break;

    case LVN_ITEMCHANGING:
        {
            // The space bar would give started items a check box again
            LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)pnmh;
            if (pnmh->hwndFrom == _hwndQueue && (pnmlv->uNewState & LVIS_STATEIMAGEMASK) &&
                pnmlv->iItem < g_queue.GetStartedCount())
            {
                return TRUE;
            }
        }
        break;

    case LVN_ITEMCHANGED:
        {
            LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)pnmh;
            UINT uChanged = pnmlv->uNewState ^ pnmlv->uOldState;

            if (pnmh->hwndFrom == _hwndQueue && (uChanged & LVIS_STATEIMAGEMASK))
            {
                g_queue.SetChecked(pnmlv->iItem, ListView_IsChecked(_hwndQueue, pnmlv->iItem));
            }
            if (uChanged & (LVIS_SELECTED | LVIS_STATEIMAGEMASK))
            {
                // Both of them decide which commands are available
                SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
            }
        }
        break;

    case NM_DBLCLK:
        if (pnmh->hwndFrom == _hwndFinished && v_IsCommandEnabled(IDM_QUEUE_DETAILS))
        {
            v_OnCommand(IDM_QUEUE_DETAILS);
        }
        break;

    case LVN_KEYDOWN:
        if (pnmh->hwndFrom == _hwndQueue && ((LPNMLVKEYDOWN)pnmh)->wVKey == VK_DELETE)
        {
            v_OnCommand(IDM_QUEUE_REMOVE);
        }
        break;

    default:
        break;
    }

    return 0;
}
