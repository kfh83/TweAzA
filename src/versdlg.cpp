#include "precomp.h"
#include "versdlg.h"
#include "catalog.h"
#include "cwndproc.h"
#include "download.h"
#include "json.h"
#include "library.h"
#include "modver.h"
#include "queue.h"
#include "resource.h"
#include "util.h"
#include "windhawk.h"

#define VDM_VERSIONS        (WM_APP + 1)    // from Download_Start

static const COLUMNDEF c_rgcdVersions[] =
{
    { IDS_COL_VERSION,      90,     LVCFMT_LEFT },
    { IDS_COL_RELEASED,     90,     LVCFMT_LEFT },
    { IDS_COL_STATUS,       150,    LVCFMT_LEFT },
};

class CVersionsDialog : public CImpDlgProc
{
public:
    CVersionsDialog(const MODINFO *pmod) : _pmod(pmod), _idDownload(0) { }

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _OnDestroy();
    void _OnVersions(DOWNLOAD *pdl);
    void _FillList(const DOWNLOAD *pdl);
    LRESULT _OnNotify(LPNMHDR pnmh);
    BOOL _CanInstall();
    void _Install();

    const MODINFO   *_pmod;
    UINT            _idDownload;    // 0 if we are not waiting for it
};

void CVersionsDialog::_OnInitDialog()
{
    // The lParam says whether that version can be installed
    HWND hwndList = GetDlgItem(_hwnd, IDC_VERSIONS);
    ListView_SetExtendedListViewStyle(hwndList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    ListView_SetImageList(hwndList, g_himlSmall, LVSIL_SMALL);
    ListView_AddColumns(hwndList, c_rgcdVersions, ARRAYSIZE(c_rgcdVersions));
    SetDlgItemText(_hwnd, IDC_VERSIONMOD, _pmod->pszTitle);

    WCHAR wzPath[256];
    if (ModVersion_GetListPath(_pmod->pszId, wzPath, ARRAYSIZE(wzPath)))
    {
        _idDownload = Download_Start(_hwnd, VDM_VERSIONS, SZ_MODSHOST, wzPath);
    }
}

void CVersionsDialog::_OnDestroy()
{
    // Nobody is going to get to these otherwise
    MSG msg;
    while (PeekMessage(&msg, _hwnd, VDM_VERSIONS, VDM_VERSIONS, PM_REMOVE))
    {
        Download_Free((DOWNLOAD *)msg.lParam);
    }
}

void CVersionsDialog::_OnVersions(DOWNLOAD *pdl)
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_VERSIONS);
    _idDownload = 0;
    if (pdl->pch)
    {
        SetWindowRedraw(hwndList, FALSE);
        _FillList(pdl);
        SetWindowRedraw(hwndList, TRUE);
    }
    Download_Free(pdl);

    // If it is still empty there is another reason for that now
    SendMessage(hwndList, LVM_RESETEMPTYTEXT, 0, 0);
    InvalidateRect(hwndList, NULL, TRUE);
    ListView_SetItemState(hwndList, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

void CVersionsDialog::_FillList(const DOWNLOAD *pdl)
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_VERSIONS);
    int iMod = g_library.FindMod(_pmod);
    LPCTSTR pszInstalled = (iMod >= 0) ? g_library.GetMod(iMod)->pmod->pszVersion : NULL;
    const MODINFO *pmodLatest = g_catalog.Find(_pmod->pszId);

    CJsonReader json(pdl->pch, pdl->cch);
    MODVERSION mv;
    json.BeginArray();
    while (ModVersion_Read(&json, &mv))
    {
        if (!ModVersion_IsValid(mv.szVersion))
        {
            continue;
        }

        BOOL fOK = TRUE;
        TCHAR szDate[80];
        TCHAR szStatus[128];
        szStatus[0] = TEXT('\0');
        FormatDate(mv.dReleased, szDate, ARRAYSIZE(szDate));
        if (pszInstalled && StrCmp(pszInstalled, mv.szVersion) == 0)
        {
            LoadString(g_hinst, IDS_STATE_INSTALLED, szStatus, ARRAYSIZE(szStatus));
            fOK = FALSE;
        }
        else if (mv.szNeeds[0] && !Windhawk_IsVersion(mv.szNeeds))
        {
            TCHAR szFormat[80];
            LoadString(g_hinst, IDS_VERSION_NEEDS, szFormat, ARRAYSIZE(szFormat));
            wnsprintf(szStatus, ARRAYSIZE(szStatus), szFormat, mv.szNeeds);
            fOK = FALSE;
        }
        else if (pmodLatest && StrCmp(pmodLatest->pszVersion, mv.szVersion) == 0)
        {
            LoadString(g_hinst, IDS_VERSION_LATEST, szStatus, ARRAYSIZE(szStatus));
        }

        // The latest one goes to the top
        const LPCTSTR rgpsz[] = { mv.szVersion, szDate, szStatus };
        ListView_AddRow(hwndList, 0, II_MOD, fOK, rgpsz, ARRAYSIZE(rgpsz));
    }

    if (!json.IsValid())
    {
        ListView_DeleteAllItems(hwndList);
    }
}

BOOL CVersionsDialog::_CanInstall()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_VERSIONS);
    int iItem = ListView_GetNextItem(hwndList, -1, LVNI_SELECTED);
    return iItem >= 0 && ListView_GetParam(hwndList, iItem);
}

void CVersionsDialog::_Install()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_VERSIONS);
    TCHAR szVersion[80];
    ListView_GetItemText(hwndList, ListView_GetNextItem(hwndList, -1, LVNI_SELECTED), 0,
                         szVersion, ARRAYSIZE(szVersion));
    const MODINFO *pmod = ModVersion_Create(_pmod, szVersion);
    if (pmod)
    {
        g_queue.Add(pmod, TRUE);
    }
}

LRESULT CVersionsDialog::_OnNotify(LPNMHDR pnmh)
{
    switch (pnmh->code)
    {
    case LVN_ITEMCHANGED:
        EnableWindow(GetDlgItem(_hwnd, IDOK), _CanInstall());
        break;

    case NM_DBLCLK:
        if (((LPNMITEMACTIVATE)pnmh)->iItem >= 0)
        {
            SendMessage(_hwnd, WM_COMMAND, IDOK, 0);
        }
        break;

    case LVN_GETEMPTYMARKUP:
        {
            NMLVEMPTYMARKUP *pnmem = (NMLVEMPTYMARKUP *)pnmh;
            pnmem->dwFlags = EMF_CENTERED;
            LoadStringW(g_hinst, _idDownload ? IDS_LOADING : IDS_VERSIONSFAILED,
                        pnmem->szMarkup, ARRAYSIZE(pnmem->szMarkup));
        }
        return TRUE;

    default:
        break;
    }
    return 0;
}

INT_PTR CVersionsDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_DESTROY:
        _OnDestroy();
        return TRUE;

    case VDM_VERSIONS:
        _OnVersions((DOWNLOAD *)lParam);
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK && _CanInstall())
        {
            _Install();
            EndDialog(hwnd, IDOK);
        }
        else if (LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hwnd, IDCANCEL);
        }
        return TRUE;

    case WM_NOTIFY:
        if (((LPNMHDR)lParam)->idFrom == IDC_VERSIONS)
        {
            SetWindowLongPtr(hwnd, DWLP_MSGRESULT, _OnNotify((LPNMHDR)lParam));
            return TRUE;
        }
        break;

    default:
        break;
    }
    return FALSE;
}

BOOL Versions_CanShow(const MODINFO *pmod)
{
    int iQueue = g_queue.Find(pmod);
    return !ModInfo_IsLocal(pmod->pszId) && (iQueue < 0 || iQueue >= g_queue.GetStartedCount());
}

void Versions_Show(HWND hwnd, const MODINFO *pmod)
{
    CVersionsDialog dlg(pmod);
    dlg.DoModal(hwnd, IDD_VERSIONS);
}
