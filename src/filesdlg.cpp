#include "precomp.h"
#include "filesdlg.h"
#include "library.h"
#include "modfile.h"
#include "queue.h"
#include "resource.h"
#include "util.h"

#define CCH_FILES           (64 * 1024)     // for all of the names together

static const COLUMNDEF c_rgcdFiles[] =
{
    { IDS_COL_MOD,          155,    LVCFMT_LEFT },
    { IDS_COL_VERSION,      50,     LVCFMT_LEFT },
    { IDS_COL_FILE,         125,    LVCFMT_LEFT },
    { IDS_COL_STATUS,       225,    LVCFMT_LEFT },
};

CFilesDialog::CFilesDialog() : _pszFiles(NULL), _fLoading(FALSE)
{
}

BOOL CFilesDialog::Show(HWND hwndOwner)
{
    _pszFiles = (LPTSTR)LocalAlloc(LPTR, CCH_FILES * sizeof(TCHAR));
    if (!_pszFiles)
    {
        return FALSE;
    }

    // n.b. there are nulls in this one
    TCHAR szFilter[256];
    TCHAR szTitle[80];
    ZeroMemory(szFilter, sizeof(szFilter));
    LoadString(g_hinst, IDS_MODFILTER, szFilter, ARRAYSIZE(szFilter) - 1);
    LoadString(g_hinst, IDS_INSTALLFILES, szTitle, ARRAYSIZE(szTitle));

    OPENFILENAME ofn = { sizeof(ofn) };
    ofn.hwndOwner   = hwndOwner;
    ofn.lpstrFilter = szFilter;
    ofn.lpstrFile   = _pszFiles;
    ofn.nMaxFile    = CCH_FILES;
    ofn.lpstrTitle  = szTitle;
    ofn.Flags       = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY |
                      OFN_NOCHANGEDIR;

    BOOL fRet = FALSE;
    if (GetOpenFileName(&ofn))
    {
        fRet = (DoModal(hwndOwner, IDD_INSTALLFILES) == IDOK);
    }
    else if (CommDlgExtendedError() == FNERR_BUFFERTOOSMALL)
    {
        ShowMessage(hwndOwner, IDS_TOOMANYFILES, NULL);
    }
    LocalFree(_pszFiles);
    _pszFiles = NULL;
    return fRet;
}

const MODINFO *CFilesDialog::_GetMod(int iItem)
{
    return (const MODINFO *)ListView_GetParam(GetDlgItem(_hwnd, IDC_FILES), iItem);
}

// What is going to happen to the mod.  *pfOK is FALSE if it can't be installed.
void CFilesDialog::_GetStatus(const MODINFO *pmod, LPTSTR pszText, int cchText, BOOL *pfOK)
{
    // Only one of them can win
    for (int i = ListView_GetItemCount(GetDlgItem(_hwnd, IDC_FILES)) - 1; i >= 0; i--)
    {
        if (_GetMod(i) && StrCmp(_GetMod(i)->pszId, pmod->pszId) == 0)
        {
            LoadString(g_hinst, IDS_FILE_SAMEID, pszText, cchText);
            *pfOK = FALSE;
            return;
        }
    }
    if (g_queue.Find(pmod) >= 0)
    {
        LoadString(g_hinst, IDS_FILE_QUEUED, pszText, cchText);
        *pfOK = FALSE;
        return;
    }

    int iMod = g_library.FindMod(pmod);
    TCHAR szFormat[80];
    LoadString(g_hinst, (iMod >= 0) ? IDS_FILE_REPLACES : IDS_FILE_NEW, szFormat, ARRAYSIZE(szFormat));

    // n.b. only the first one has something to format
    wnsprintf(pszText, cchText, szFormat, (iMod >= 0) ? g_library.GetMod(iMod)->pmod->pszVersion : TEXT(""));
    *pfOK = TRUE;
}

void CFilesDialog::_AddFile(LPCTSTR pszPath)
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_FILES);
    const MODINFO *pmod;
    TCHAR szStatus[128];
    BOOL fOK = FALSE;
    UINT ids = ModFile_Create(pszPath, 0, NULL, &pmod);
    if (ids)
    {
        LoadString(g_hinst, ids, szStatus, ARRAYSIZE(szStatus));
    }
    else
    {
        _GetStatus(pmod, szStatus, ARRAYSIZE(szStatus), &fOK);
    }

    LPCTSTR pszFile = PathFindFileName(pszPath);
    const LPCTSTR rgpsz[] =
    {
        pmod ? pmod->pszTitle : pszFile, pmod ? pmod->pszVersion : TEXT(""), pszFile, szStatus
    };
    int iItem = ListView_GetItemCount(hwndList);
    ListView_AddRow(hwndList, iItem, II_MOD, fOK ? (LPARAM)pmod : 0, rgpsz, ARRAYSIZE(rgpsz));
    ListView_ShowCheckBox(hwndList, iItem, fOK);
    if (fOK)
    {
        ListView_SetCheckState(hwndList, iItem, TRUE);
    }
}

void CFilesDialog::_OnInitDialog()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_FILES);
    ListView_SetExtendedListViewStyle(hwndList, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT |
                                                LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    ListView_SetImageList(hwndList, g_himlSmall, LVSIL_SMALL);
    ListView_AddColumns(hwndList, c_rgcdFiles, ARRAYSIZE(c_rgcdFiles));

    // One file is just its path.  More of them are the folder, and then all of the
    // names.
    HCURSOR hcurOld = SetCursor(LoadCursor(NULL, IDC_WAIT));
    _fLoading = TRUE;
    LPCTSTR psz = _pszFiles + lstrlen(_pszFiles) + 1;
    if (!*psz)
    {
        _AddFile(_pszFiles);
    }
    for (; *psz; psz += lstrlen(psz) + 1)
    {
        TCHAR szPath[MAX_PATH];
        if (PathCombine(szPath, _pszFiles, psz))
        {
            _AddFile(szPath);
        }
    }
    _fLoading = FALSE;
    SetCursor(hcurOld);
    _UpdateButton();
}

void CFilesDialog::_UpdateButton()
{
    EnableWindow(GetDlgItem(_hwnd, IDOK), ListView_HasChecked(GetDlgItem(_hwnd, IDC_FILES)));
}

void CFilesDialog::_Install()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_FILES);
    for (int i = 0; i < ListView_GetItemCount(hwndList); i++)
    {
        if (ListView_IsChecked(hwndList, i))
        {
            g_queue.Add(_GetMod(i), TRUE);
        }
    }
}

INT_PTR CFilesDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK)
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
        if (!_fLoading && ((LPNMHDR)lParam)->idFrom == IDC_FILES)
        {
            LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)lParam;
            if (pnmlv->hdr.code == LVN_ITEMCHANGING)
            {
                // The space bar would give the bad ones a check box
                SetWindowLongPtr(hwnd, DWLP_MSGRESULT,
                                 (pnmlv->uNewState & LVIS_STATEIMAGEMASK) && !_GetMod(pnmlv->iItem));
                return TRUE;
            }
            if (pnmlv->hdr.code == LVN_ITEMCHANGED)
            {
                _UpdateButton();
            }
        }
        break;

    default:
        break;
    }
    return FALSE;
}
