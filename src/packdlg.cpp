#include "precomp.h"
#include "packdlg.h"
#include "catalog.h"
#include "library.h"
#include "modfile.h"
#include "packfile.h"
#include "queue.h"
#include "resource.h"
#include "util.h"

//****************************************************************************
//
//  Sharing
//

// NO Localize
static const TCHAR c_szPackExtension[] = TEXT("twp");

// As long as there is room for it
static void _AddTitle(LPTSTR pszTitles, int cchTitles, LPCTSTR pszTitle)
{
    if (pszTitles[0])
    {
        StrCatBuff(pszTitles, TEXT(", "), cchTitles);
    }
    StrCatBuff(pszTitles, pszTitle, cchTitles);
}

// Whether there is something like C:\Users\Name in the settings
static BOOL _HasPaths(const CStoredValues *pstore)
{
    for (int i = 0; i < pstore->GetCount(); i++)
    {
        LPCTSTR pszValue = pstore->GetValue(i)->pszValue;
        for (LPCTSTR psz = StrStr(pszValue, TEXT(":\\")); psz; psz = StrStr(psz + 1, TEXT(":\\")))
        {
            if (psz > pszValue && IsCharAlpha(psz[-1]))
            {
                return TRUE;
            }
        }
    }
    return FALSE;
}

// Whether there is something like C:\Users\Name in the source code, where every
// backslash may be there twice.  Any other path is fine, mods need those.
static BOOL _HasUserPath(const MODSOURCE *pms)
{
    static const char c_szUsers[] = "\\Users\\";    // NO Localize
    const UINT cchUsers = ARRAYSIZE(c_szUsers) - 1;
    for (UINT i = 0; i + cchUsers <= pms->cch; i++)
    {
        if (pms->pch[i] == '\\' && StrCmpNIA(&pms->pch[i], c_szUsers, cchUsers) == 0)
        {
            return TRUE;
        }
    }
    return FALSE;
}

// Whether we have the source code of a local mod.  A draft doesn't count, that may
// not even compile.
static BOOL _CanShare(const PACKMOD *ppm)
{
    return ppm->pmod && ppm->pmod->psrc;
}

// Sets up what is the same for both of the dialogs.  n.b. there are nulls in the
// filter.
static void _InitFileDialog(OPENFILENAME *pofn, HWND hwnd, LPTSTR pszFilter, int cchFilter, LPTSTR pszPath)
{
    ZeroMemory(pszFilter, cchFilter * sizeof(TCHAR));
    LoadString(g_hinst, IDS_PACKFILTER, pszFilter, cchFilter - 1);

    ZeroMemory(pofn, sizeof(*pofn));
    pofn->lStructSize = sizeof(*pofn);
    pofn->hwndOwner   = GetAncestor(hwnd, GA_ROOT);
    pofn->lpstrFilter = pszFilter;
    pofn->lpstrFile   = pszPath;
    pofn->nMaxFile    = MAX_PATH;
    pofn->lpstrDefExt = c_szPackExtension;
}

// Lets the user decide about the local mods, and about paths.  FALSE if there is
// nothing to export, or the user has canceled.
static BOOL _PrepareExport(HWND hwnd, const MODPACK *ppack, HDPA hdpaShared)
{
    const HDPA rghdpa[] = { ppack->hdpaMods, ppack->hdpaMissing };
    BOOL fHasLocal = FALSE;
    BOOL fHasMods = FALSE;
    for (int i = 0; i < ARRAYSIZE(rghdpa); i++)
    {
        for (int j = 0; j < DPA_GetPtrCount(rghdpa[i]); j++)
        {
            const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(rghdpa[i], j);
            BOOL fLocal = ModInfo_IsLocal(ppm->pszId);
            fHasLocal = fHasLocal || fLocal;
            fHasMods = fHasMods || !fLocal || _CanShare(ppm);
        }
    }
    if (!fHasMods)
    {
        ShowMessage(hwnd, IDS_PACK_NOTHINGTOEXPORT, ppack->szName);
        return FALSE;
    }

    if (fHasLocal)
    {
        CPackExportDialog dlg;
        if (!dlg.Show(GetAncestor(hwnd, GA_ROOT), ppack, hdpaShared))
        {
            return FALSE;
        }
    }

    TCHAR szPaths[512];
    szPaths[0] = TEXT('\0');
    for (int i = 0; i < ARRAYSIZE(rghdpa); i++)
    {
        for (int j = 0; j < DPA_GetPtrCount(rghdpa[i]); j++)
        {
            const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(rghdpa[i], j);
            BOOL fShared = DPA_GetPtrIndex(hdpaShared, ppm) >= 0;
            if ((fShared || !ModInfo_IsLocal(ppm->pszId)) &&
                (_HasPaths(&ppm->store) || (fShared && _HasUserPath(ppm->pmod->psrc))))
            {
                _AddTitle(szPaths, ARRAYSIZE(szPaths), ppm->pszTitle);
            }
        }
    }
    return !szPaths[0] || ConfirmAction(hwnd, IDS_PACK_HASPATHS, szPaths);
}

void Pack_Export(HWND hwnd, const MODPACK *ppack)
{
    HDPA hdpaShared = DPA_Create(4);
    if (!hdpaShared || !_PrepareExport(hwnd, ppack, hdpaShared))
    {
        DPA_Destroy(hdpaShared);
        return;
    }

    // The name can have anything in it, but a file name can't
    TCHAR szPath[MAX_PATH];
    StrCpyN(szPath, ppack->szName, ARRAYSIZE(szPath));
    for (LPTSTR psz = szPath; *psz; psz++)
    {
        if (*psz < TEXT(' ') || StrChr(TEXT("\\/:*?\"<>|"), *psz))
        {
            *psz = TEXT('_');
        }
    }

    OPENFILENAME ofn;
    TCHAR szFilter[128];
    _InitFileDialog(&ofn, hwnd, szFilter, ARRAYSIZE(szFilter), szPath);
    ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetSaveFileName(&ofn))
    {
        LONG lRet = PackFile_Export(szPath, ppack, hdpaShared);
        if (lRet != ERROR_SUCCESS)
        {
            ShowError(hwnd, IDS_PACK_NOTEXPORTED, lRet);
        }
    }
    DPA_Destroy(hdpaShared);
}

HDPA Pack_Import(HWND hwnd, LPCTSTR pszPath)
{
    OPENFILENAME ofn;
    TCHAR szFilter[128];
    TCHAR szPath[MAX_PATH];
    if (!pszPath)
    {
        szPath[0] = TEXT('\0');
        _InitFileDialog(&ofn, hwnd, szFilter, ARRAYSIZE(szFilter), szPath);
        ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
        if (!GetOpenFileName(&ofn))
        {
            return NULL;
        }
        pszPath = szPath;
    }

    HDPA hdpaPacks = DPA_Create(4);
    if (hdpaPacks)
    {
        LONG lRet = PackFile_Import(pszPath, hdpaPacks);
        if (lRet != ERROR_SUCCESS)
        {
            // n.b. there is nothing in the list
            DPA_Destroy(hdpaPacks);
            hdpaPacks = NULL;
            if (lRet == ERROR_INVALID_DATA)
            {
                ShowMessage(hwnd, IDS_PACK_NOTAPACK, PathFindFileName(pszPath));
            }
            else
            {
                ShowError(hwnd, IDS_PACK_NOTIMPORTED, lRet);
            }
        }
    }
    return hdpaPacks;
}

// Whether there is nothing to install for the mod
static BOOL _IsUpToDate(const PACKMOD *ppm)
{
    if (!ppm->pmod || !ppm->src.pch)
    {
        return ppm->pmod != NULL;
    }
    const MODSOURCE *pms = ppm->pmod->psrc;
    return pms && pms->cch == ppm->src.cch && memcmp(pms->pch, ppm->src.pch, pms->cch) == 0;
}

BOOL Pack_HasNewSources(const MODPACK *ppack)
{
    const HDPA rghdpa[] = { ppack->hdpaMods, ppack->hdpaMissing };
    for (int i = 0; i < ARRAYSIZE(rghdpa); i++)
    {
        for (int j = 0; j < DPA_GetPtrCount(rghdpa[i]); j++)
        {
            const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(rghdpa[i], j);
            if (ppm->src.pch && !_IsUpToDate(ppm))
            {
                return TRUE;
            }
        }
    }
    return FALSE;
}

//****************************************************************************
//
//  CPackExportDialog
//

static const COLUMNDEF c_rgcdExport[] =
{
    { IDS_COL_MOD,          200,    LVCFMT_LEFT },
    { IDS_COL_VERSION,      60,     LVCFMT_LEFT },
    { IDS_COL_STATUS,       140,    LVCFMT_LEFT },
};

CPackExportDialog::CPackExportDialog() : _ppack(NULL), _hdpaShared(NULL), _fHasOthers(FALSE),
                                         _fLoading(FALSE)
{
}

BOOL CPackExportDialog::Show(HWND hwndOwner, const MODPACK *ppack, HDPA hdpaShared)
{
    _ppack = ppack;
    _hdpaShared = hdpaShared;
    return DoModal(hwndOwner, IDD_PACKEXPORT) == IDOK;
}

void CPackExportDialog::_OnInitDialog()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_FILES);
    ListView_SetExtendedListViewStyle(hwndList, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT |
                                                LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    ListView_SetImageList(hwndList, g_himlSmall, LVSIL_SMALL);
    ListView_AddColumns(hwndList, c_rgcdExport, ARRAYSIZE(c_rgcdExport));

    // n.b. none of them are checked, nobody should share their work by accident
    _fLoading = TRUE;
    int iItem = 0;
    const HDPA rghdpa[] = { _ppack->hdpaMods, _ppack->hdpaMissing };
    for (int i = 0; i < ARRAYSIZE(rghdpa); i++)
    {
        for (int j = 0; j < DPA_GetPtrCount(rghdpa[i]); j++)
        {
            const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(rghdpa[i], j);
            if (!ModInfo_IsLocal(ppm->pszId))
            {
                _fHasOthers = TRUE;
                continue;
            }

            BOOL fOK = _CanShare(ppm);
            TCHAR szStatus[80];
            LoadString(g_hinst, fOK ? IDS_STATE_INSTALLED : ppm->pmod ? IDS_PACK_NOSOURCE : IDS_PACK_NOTINSTALLED,
                       szStatus, ARRAYSIZE(szStatus));
            const LPCTSTR rgpsz[] =
            {
                ppm->pmod ? ppm->pmod->pszTitle : ppm->pszTitle,
                ppm->pmod ? ppm->pmod->pszVersion : TEXT(""), szStatus
            };
            ListView_AddRow(hwndList, iItem, II_MOD, fOK ? (LPARAM)ppm : 0, rgpsz, ARRAYSIZE(rgpsz));
            ListView_ShowCheckBox(hwndList, iItem++, fOK);
        }
    }
    _fLoading = FALSE;
    _UpdateButton();
}

void CPackExportDialog::_UpdateButton()
{
    EnableWindow(GetDlgItem(_hwnd, IDOK), _fHasOthers || ListView_HasChecked(GetDlgItem(_hwnd, IDC_FILES)));
}

void CPackExportDialog::_Share()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_FILES);
    for (int i = 0; i < ListView_GetItemCount(hwndList); i++)
    {
        if (ListView_IsChecked(hwndList, i))
        {
            DPA_AppendPtr(_hdpaShared, (void *)ListView_GetParam(hwndList, i));
        }
    }
}

INT_PTR CPackExportDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK)
        {
            _Share();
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
                // Same as in CFilesDialog, for the space bar
                SetWindowLongPtr(hwnd, DWLP_MSGRESULT, (pnmlv->uNewState & LVIS_STATEIMAGEMASK) &&
                                                       !ListView_GetParam(pnmlv->hdr.hwndFrom, pnmlv->iItem));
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

//****************************************************************************
//
//  CSourceDialog
//
//  Only for reading, the mod isn't ours yet.
//

class CSourceDialog : public CImpDlgProc
{
public:
    CSourceDialog(const MODINFO *pmod) : _pmod(pmod) { }

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    const MODINFO *_pmod;           // one with a pfile that has the source code
};

INT_PTR CSourceDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        {
            HWND hwndText = GetDlgItem(hwnd, IDC_SOURCETEXT);
            LPWSTR pwz = ModSource_GetText(&_pmod->pfile->src);
            SetWindowText(hwnd, _pmod->pszTitle);
            SetWindowFont(hwndText, g_hfontCode, FALSE);
            Edit_LimitText(hwndText, 0);
            if (pwz)
            {
                SetWindowTextW(hwndText, pwz);
                LocalFree(pwz);
            }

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

//****************************************************************************
//
//  CPackInstallDialog
//

static const COLUMNDEF c_rgcdInstall[] =
{
    { IDS_COL_MOD,          215,    LVCFMT_LEFT },
    { IDS_COL_VERSION,      60,     LVCFMT_LEFT },
    { IDS_COL_FROM,         90,     LVCFMT_LEFT },
    { IDS_COL_STATUS,       190,    LVCFMT_LEFT },
};

CPackInstallDialog::CPackInstallDialog() : _ppack(NULL), _fLoading(FALSE)
{
}

void CPackInstallDialog::Show(HWND hwndOwner, const MODPACK *ppack)
{
    _ppack = ppack;
    if (DPA_GetPtrCount(ppack->hdpaMissing) > 0 || Pack_HasNewSources(ppack))
    {
        DoModal(hwndOwner, IDD_PACKINSTALL);
    }
}

// NULL if it can't be installed
const MODINFO *CPackInstallDialog::_GetMod(int iItem)
{
    return (const MODINFO *)ListView_GetParam(GetDlgItem(_hwnd, IDC_FILES), iItem);
}

void CPackInstallDialog::_AddMod(const PACKMOD *ppm)
{
    BOOL fFile = (ppm->src.pch != NULL);
    const MODINFO *pmod;
    UINT ids = 0;
    if (fFile)
    {
        // n.b. don't believe what the file says about the mod, the source code is
        // what gets installed
        ids = ModFile_CreateFromSource(&ppm->src, &pmod);
        if (!ids && StrCmp(pmod->pszId, ppm->pszId) != 0)
        {
            ids = IDS_PACK_WRONGID;
        }
    }
    else
    {
        pmod = g_catalog.Find(ppm->pszId);
        if (!pmod)
        {
            ids = (g_catalog.IsLoaded() || ModInfo_IsLocal(ppm->pszId)) ? IDS_PACK_NOTONWEB :
                                                                         IDS_STATUS_NOCATALOG;
        }
    }
    if (!ids && g_queue.Find(pmod) >= 0)
    {
        ids = IDS_FILE_QUEUED;
    }

    BOOL fOK = (ids == 0);
    if (fOK)
    {
        ids = ppm->pmod ? IDS_FILE_REPLACES : IDS_FILE_NEW;
    }

    // n.b. only IDS_FILE_REPLACES has something to format
    TCHAR szFormat[80];
    TCHAR szStatus[128];
    TCHAR szFrom[40];
    LoadString(g_hinst, ids, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szStatus, ARRAYSIZE(szStatus), szFormat, ppm->pmod ? ppm->pmod->pszVersion : TEXT(""));
    szFrom[0] = TEXT('\0');
    if (fFile || !ModInfo_IsLocal(ppm->pszId))
    {
        LoadString(g_hinst, fFile ? IDS_PACK_FROMFILE : IDS_PACK_FROMWEB, szFrom, ARRAYSIZE(szFrom));
    }

    const LPCTSTR rgpsz[] =
    {
        pmod ? pmod->pszTitle : ppm->pszTitle, pmod ? pmod->pszVersion : TEXT(""), szFrom, szStatus
    };
    HWND hwndList = GetDlgItem(_hwnd, IDC_FILES);
    int iItem = ListView_GetItemCount(hwndList);
    ListView_AddRow(hwndList, iItem, II_MOD, fOK ? (LPARAM)pmod : 0, rgpsz, ARRAYSIZE(rgpsz));
    ListView_ShowCheckBox(hwndList, iItem, fOK);
    if (fOK && !fFile)
    {
        ListView_SetCheckState(hwndList, iItem, TRUE);
    }
}

void CPackInstallDialog::_OnInitDialog()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_FILES);
    ListView_SetExtendedListViewStyle(hwndList, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT |
                                                LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    ListView_SetImageList(hwndList, g_himlSmall, LVSIL_SMALL);
    ListView_AddColumns(hwndList, c_rgcdInstall, ARRAYSIZE(c_rgcdInstall));

    // The ones from the web site come first
    _fLoading = TRUE;
    const HDPA rghdpa[] = { _ppack->hdpaMissing, _ppack->hdpaMods };
    for (int fFile = FALSE; fFile <= TRUE; fFile++)
    {
        for (int i = 0; i < ARRAYSIZE(rghdpa); i++)
        {
            for (int j = 0; j < DPA_GetPtrCount(rghdpa[i]); j++)
            {
                const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(rghdpa[i], j);
                if ((ppm->src.pch != NULL) == fFile && !_IsUpToDate(ppm))
                {
                    _AddMod(ppm);
                }
            }
        }
    }
    _fLoading = FALSE;
    _UpdateButtons();
}

const MODINFO *CPackInstallDialog::_GetSelectedFileMod()
{
    int iItem = ListView_GetNextItem(GetDlgItem(_hwnd, IDC_FILES), -1, LVNI_SELECTED);
    const MODINFO *pmod = (iItem >= 0) ? _GetMod(iItem) : NULL;
    return (pmod && pmod->pfile) ? pmod : NULL;
}

void CPackInstallDialog::_UpdateButtons()
{
    EnableWindow(GetDlgItem(_hwnd, IDOK), ListView_HasChecked(GetDlgItem(_hwnd, IDC_FILES)));
    EnableWindow(GetDlgItem(_hwnd, IDC_VIEWSOURCE), _GetSelectedFileMod() != NULL);
}

void CPackInstallDialog::_Install()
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

INT_PTR CPackInstallDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_VIEWSOURCE:
            if (_GetSelectedFileMod())
            {
                CSourceDialog dlg(_GetSelectedFileMod());
                dlg.DoModal(hwnd, IDD_SOURCE);
            }
            break;

        case IDOK:
            _Install();
            EndDialog(hwnd, IDOK);
            break;

        case IDCANCEL:
            EndDialog(hwnd, IDCANCEL);
            break;
        }
        return TRUE;

    case WM_NOTIFY:
        if (!_fLoading && ((LPNMHDR)lParam)->idFrom == IDC_FILES)
        {
            LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)lParam;
            if (pnmlv->hdr.code == LVN_ITEMCHANGING)
            {
                // Same as in CFilesDialog, for the space bar
                SetWindowLongPtr(hwnd, DWLP_MSGRESULT,
                                 (pnmlv->uNewState & LVIS_STATEIMAGEMASK) && !_GetMod(pnmlv->iItem));
                return TRUE;
            }
            if (pnmlv->hdr.code == LVN_ITEMCHANGED)
            {
                _UpdateButtons();
            }
        }
        break;

    default:
        break;
    }
    return FALSE;
}

//****************************************************************************
//
//  CPackDialog
//

CPackDialog::CPackDialog() : _iPack(-1), _pmodFirst(NULL)
{
}

int CPackDialog::Show(HWND hwndOwner, int iPack, const MODINFO *pmodFirst)
{
    _iPack = iPack;
    _pmodFirst = pmodFirst;
    return (DoModal(hwndOwner, IDD_PACK) == IDOK) ? _iPack : -1;
}

void CPackDialog::_OnInitDialog()
{
    TCHAR szText[80];
    LoadString(g_hinst, (_iPack < 0) ? IDS_NEWPACK : IDS_EDITPACK, szText, ARRAYSIZE(szText));
    SetWindowText(_hwnd, szText);

    HWND hwndList = GetDlgItem(_hwnd, IDC_PACKMODS);
    ListView_SetExtendedListViewStyle(hwndList, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT |
                                                LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    ListView_SetImageList(hwndList, g_himlSmall, LVSIL_SMALL);

    // Always leave room for the scroll bar, so that it doesn't need a second one
    RECT rc;
    GetClientRect(hwndList, &rc);
    LVCOLUMN lvc = { 0 };
    lvc.mask = LVCF_WIDTH;
    lvc.cx   = rc.right - GetSystemMetrics(SM_CXVSCROLL);
    ListView_InsertColumn(hwndList, 0, &lvc);

    for (int i = 0; i < g_library.GetModCount(); i++)
    {
        const MODINFO *pmod = g_library.GetMod(i)->pmod;
        ListView_AddRow(hwndList, i, II_MOD, (LPARAM)pmod, &pmod->pszTitle, 1);
        ListView_SetCheckState(hwndList, i, (_iPack >= 0) ? g_library.IsInPack(_iPack, pmod) :
                                                            (pmod == _pmodFirst));
        if (_iPack < 0 && pmod == _pmodFirst)
        {
            ListView_EnsureVisible(hwndList, i, FALSE);
        }
    }

    // The mods that are not installed come last, they can only be taken out
    int cMissing = (_iPack >= 0) ? g_library.GetMissingCount(_iPack) : 0;
    for (int i = 0; i < cMissing; i++)
    {
        TCHAR szFormat[40];
        TCHAR szTitle[300];
        LoadString(g_hinst, IDS_PACK_MISSINGMOD, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szTitle, ARRAYSIZE(szTitle), szFormat, g_library.GetMissing(_iPack, i)->pszTitle);

        LPCTSTR pszTitle = szTitle;
        int iItem = g_library.GetModCount() + i;
        ListView_AddRow(hwndList, iItem, II_MOD, 0, &pszTitle, 1);
        ListView_SetCheckState(hwndList, iItem, TRUE);
    }

    // n.b. a new one starts out with the title of the dialog as its name
    const MODPACK *ppack = (_iPack < 0) ? NULL : g_library.GetPack(_iPack);
    TCHAR szAuthor[ARRAYSIZE(ppack->szAuthor)];
    UserOption_ReadText(SZ_OPTPACKAUTHOR, szAuthor, ARRAYSIZE(szAuthor));
    const struct
    {
        int     id;
        int     cch;
        LPCTSTR psz;
    } rgFields[] =
    {
        { IDC_PACKNAME,     ARRAYSIZE(ppack->szName),           ppack ? ppack->szName : szText },
        { IDC_PACKAUTHOR,   ARRAYSIZE(ppack->szAuthor),         ppack ? ppack->szAuthor : szAuthor },
        { IDC_PACKVERSION,  ARRAYSIZE(ppack->szVersion),        ppack ? ppack->szVersion : SZ_FIRSTPACKVERSION },
        { IDC_PACKDESC,     ARRAYSIZE(ppack->szDescription),    ppack ? ppack->szDescription : TEXT("") },
    };
    for (int i = 0; i < ARRAYSIZE(rgFields); i++)
    {
        HWND hwndEdit = GetDlgItem(_hwnd, rgFields[i].id);
        Edit_LimitText(hwndEdit, rgFields[i].cch - 1);
        SetWindowText(hwndEdit, rgFields[i].psz);
    }
}

void CPackDialog::_GetText(int id, LPTSTR pszText, int cchText)
{
    GetDlgItemText(_hwnd, id, pszText, cchText);
    Pack_CleanText(pszText);
}

// A modpack has to have a name, and a version
void CPackDialog::_UpdateButton()
{
    MODPACK pack;
    _GetText(IDC_PACKNAME, pack.szName, ARRAYSIZE(pack.szName));
    _GetText(IDC_PACKVERSION, pack.szVersion, ARRAYSIZE(pack.szVersion));
    EnableWindow(GetDlgItem(_hwnd, IDOK), pack.szName[0] && pack.szVersion[0]);
}

BOOL CPackDialog::_Save()
{
    HDPA hdpaMods = DPA_Create(16);
    if (!hdpaMods)
    {
        return FALSE;
    }

    HWND hwndList = GetDlgItem(_hwnd, IDC_PACKMODS);
    int cMods = g_library.GetModCount();
    for (int i = 0; i < cMods; i++)
    {
        if (ListView_IsChecked(hwndList, i))
        {
            DPA_AppendPtr(hdpaMods, (void *)ListView_GetParam(hwndList, i));
        }
    }

    for (int i = ListView_GetItemCount(hwndList) - 1; i >= cMods; i--)
    {
        if (!ListView_IsChecked(hwndList, i))
        {
            g_library.RemoveMissing(_iPack, i - cMods);
        }
    }

    // n.b. this is only for the text
    MODPACK pack;
    _GetText(IDC_PACKNAME, pack.szName, ARRAYSIZE(pack.szName));
    _GetText(IDC_PACKAUTHOR, pack.szAuthor, ARRAYSIZE(pack.szAuthor));
    _GetText(IDC_PACKVERSION, pack.szVersion, ARRAYSIZE(pack.szVersion));
    _GetText(IDC_PACKDESC, pack.szDescription, ARRAYSIZE(pack.szDescription));

    // The next new one is most likely from the same person.  One that is already here may
    // be from somebody else.
    if (_iPack < 0)
    {
        UserOption_WriteText(SZ_OPTPACKAUTHOR, pack.szAuthor);
    }

    _iPack = g_library.SavePack(_iPack, pack.szName, pack.szAuthor, pack.szVersion,
                                pack.szDescription, hdpaMods);
    DPA_Destroy(hdpaMods);
    return _iPack >= 0;
}

INT_PTR CPackDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(lParam);

    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;        // the name gets the focus, with all of it selected

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDC_PACKNAME:
        case IDC_PACKVERSION:
            if (HIWORD(wParam) == EN_CHANGE)
            {
                _UpdateButton();
            }
            break;

        case IDOK:
            EndDialog(hwnd, _Save() ? IDOK : IDCANCEL);
            break;

        case IDCANCEL:
            EndDialog(hwnd, IDCANCEL);
            break;
        }
        return TRUE;

    default:
        break;
    }

    return FALSE;
}

//****************************************************************************
//
//  CPackSettingsDialog
//

static const COLUMNDEF c_rgcdChanges[] =
{
    { IDS_COL_MOD,          150,    LVCFMT_LEFT },
    { IDS_COL_SETTING,      115,    LVCFMT_LEFT },
    { IDS_COL_YOURS,        100,    LVCFMT_LEFT },
    { IDS_COL_PACKS,        100,    LVCFMT_LEFT },
};

CPackSettingsDialog::CPackSettingsDialog() : _iPack(-1), _fAlert(FALSE)
{
}

int CPackSettingsDialog::Show(HWND hwndOwner, int iPack)
{
    _iPack = iPack;
    return (int)DoModal(hwndOwner, IDD_PACKSETTINGS);
}

void CPackSettingsDialog::_OnInitDialog()
{
    TCHAR szFormat[256];
    TCHAR szText[512];
    LoadString(g_hinst, IDS_PACK_QUESTION, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, g_library.GetPack(_iPack)->szName);
    SetDlgItemText(_hwnd, IDC_PACKQUESTION, szText);

    HWND hwndList = GetDlgItem(_hwnd, IDC_PACKCHANGES);
    ListView_SetExtendedListViewStyle(hwndList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                                LVS_EX_LABELTIP);
    ListView_SetImageList(hwndList, g_himlSmall, LVSIL_SMALL);
    ListView_AddColumns(hwndList, c_rgcdChanges, ARRAYSIZE(c_rgcdChanges));

    // One row for every setting that is different
    int iItem = 0;
    for (int i = 0; i < g_library.GetPackModCount(_iPack); i++)
    {
        const PACKMOD *ppm = g_library.GetPackMod(_iPack, i);
        const SETTINGVALUE *psv = g_library.GetMod(g_library.FindMod(ppm->pmod))->psv;

        for (int j = 0; j < ppm->pmod->cSettings; j++)
        {
            const MODSETTING *pss = &ppm->pmod->pSettings[j];
            if (!SettingValue_IsEqual(pss, &psv[j], &ppm->psv[j]))
            {
                TCHAR szYours[MAX_PATH];
                TCHAR szPacks[MAX_PATH];
                SettingValue_Format(pss, &psv[j], szYours, ARRAYSIZE(szYours));
                SettingValue_Format(pss, &ppm->psv[j], szPacks, ARRAYSIZE(szPacks));

                const LPCTSTR rgpsz[] = { ppm->pmod->pszTitle, pss->pszName, szYours, szPacks };
                ListView_AddRow(hwndList, iItem++, II_MOD, MAKELPARAM(i, j), rgpsz, ARRAYSIZE(rgpsz));
            }
        }
    }
    ListView_SetItemState(hwndList, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}

// lParam is the one of a row, with the index of the mod and the one of its setting.  Any of
// them can be gone if somebody has changed the mod in the meantime.
void CPackSettingsDialog::_GetPacksValue(LPARAM lParam, LPTSTR pszText, int cchText)
{
    const PACKMOD *ppm = (LOWORD(lParam) < g_library.GetPackModCount(_iPack)) ?
                         g_library.GetPackMod(_iPack, LOWORD(lParam)) : NULL;
    pszText[0] = TEXT('\0');
    if (ppm && HIWORD(lParam) < ppm->pmod->cSettings)
    {
        SettingValue_Format(&ppm->pmod->pSettings[HIWORD(lParam)], &ppm->psv[HIWORD(lParam)],
                            pszText, cchText);
    }
}

// All of it, there may not be enough room in the list
void CPackSettingsDialog::_ShowValue()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_PACKCHANGES);
    int iItem = ListView_GetNextItem(hwndList, -1, LVNI_SELECTED);
    SETTINGVALUE sv;
    sv.szText[0] = TEXT('\0');
    if (iItem >= 0)
    {
        _GetPacksValue(ListView_GetParam(hwndList, iItem), sv.szText, ARRAYSIZE(sv.szText));
    }
    _fAlert = SettingText_IsSuspicious(sv.szText);
    SetDlgItemText(_hwnd, IDC_SETTINGVALUE, sv.szText);
}

INT_PTR CPackSettingsDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDYES:
        case IDNO:
        case IDCANCEL:
            EndDialog(hwnd, LOWORD(wParam));
            break;
        }
        return TRUE;

    case WM_CTLCOLORSTATIC:
        if (_fAlert && GetDlgCtrlID((HWND)lParam) == IDC_SETTINGVALUE)
        {
            return Edit_ColorAlert((HDC)wParam);
        }
        break;

    case WM_NOTIFY:
        if (((LPNMHDR)lParam)->idFrom == IDC_PACKCHANGES)
        {
            if (((LPNMHDR)lParam)->code == NM_CUSTOMDRAW)
            {
                LPNMLVCUSTOMDRAW plvcd = (LPNMLVCUSTOMDRAW)lParam;
                SETTINGVALUE sv;
                sv.szText[0] = TEXT('\0');
                if (plvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
                {
                    _GetPacksValue(plvcd->nmcd.lItemlParam, sv.szText, ARRAYSIZE(sv.szText));
                }
                SetWindowLongPtr(hwnd, DWLP_MSGRESULT,
                                 ListView_DrawAlert(plvcd, SettingText_IsSuspicious(sv.szText)));
                return TRUE;
            }
            if (((LPNMHDR)lParam)->code == LVN_ITEMCHANGED)
            {
                _ShowValue();
            }
        }
        break;

    default:
        break;
    }

    return FALSE;
}
