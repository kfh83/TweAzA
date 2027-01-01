#include "precomp.h"
#include "packrev.h"
#include "catalog.h"
#include "resource.h"
#include "util.h"
#include "windhawk.h"

static const COLUMNDEF c_rgcdMods[] =
{
    { IDS_COL_MOD,          128,    LVCFMT_LEFT },
    { IDS_COL_FROM,         74,     LVCFMT_LEFT },
    { IDS_COL_STATUS,       72,     LVCFMT_LEFT },
};

static const COLUMNDEF c_rgcdSettings[] =
{
    { IDS_COL_SETTING,      128,    LVCFMT_LEFT },
    { IDS_COL_YOURS,        92,     LVCFMT_LEFT },
    { IDS_COL_PACKS,        100,    LVCFMT_LEFT },
};

//****************************************************************************
//
//  Settings
//
//  These are still the way that Windhawk saves them.  We only know what they are called
//  if the mod is installed.
//

static BOOL _HasSuspiciousSettings(const PACKMOD *ppm)
{
    for (int i = 0; i < ppm->store.GetCount(); i++)
    {
        if (SettingText_IsSuspicious(ppm->store.GetValue(i)->pszValue))
        {
            return TRUE;
        }
    }
    return FALSE;
}

// returns:
//      the setting that a key belongs to, or NULL
static const MODSETTING *_FindSetting(const MODINFO *pmod, LPCTSTR pszKey)
{
    for (int i = 0; i < pmod->cSettings; i++)
    {
        const MODSETTING *pss = &pmod->pSettings[i];
        if (!pss->pszKey)
        {
            continue;
        }
        if (pss->iType != ST_LINES)
        {
            if (StrCmp(pss->pszKey, pszKey) == 0)
            {
                return pss;
            }
            continue;
        }

        // Skip the number that goes into the brackets
        int cch = (int)(StrStr(pss->pszKey, TEXT("[]")) - pss->pszKey) + 1;
        if (StrCmpN(pss->pszKey, pszKey, cch) == 0)
        {
            LPCTSTR pszEnd = pszKey + cch;
            pszEnd += StrSpn(pszEnd, TEXT("0123456789"));
            if (StrCmp(pss->pszKey + cch, pszEnd) == 0)
            {
                return pss;
            }
        }
    }
    return NULL;
}

// A check box and a choice look the same as on the Settings tab, if that is really what is
// in there.  pss can be NULL.
static void _FormatValue(const MODSETTING *pss, const CStoredValues *pstore, LPCTSTR pszKey,
                         LPTSTR pszText, int cchText)
{
    LPCTSTR pszValue = pstore->Find(pszKey);
    StrCpyN(pszText, pszValue ? pszValue : TEXT(""), cchText);
    if (pszValue && !pszValue[0])
    {
        LoadString(g_hinst, IDS_VALUE_BLANK, pszText, cchText);
    }
    else if (pszValue && pss && (pss->iType == ST_BOOL || pss->iType == ST_ENUM))
    {
        SETTINGVALUE sv = { 0 };
        CStoredValues store;
        SettingValue_Read(pss, pstore, &sv);
        if (SettingValue_Write(pss, &sv, &store) && StrCmp(store.Find(pszKey), pszValue) == 0)
        {
            SettingValue_Format(pss, &sv, pszText, cchText);
        }
    }
}

//****************************************************************************
//
//  CPackReviewDialog
//

CPackReviewDialog::CPackReviewDialog() : _ppack(NULL), _ppackOld(NULL), _iPack(0), _cPacks(0),
                                         _fAlert(FALSE), _fLoading(FALSE)
{
}

int CPackReviewDialog::Show(HWND hwndOwner, const MODPACK *ppack, const MODPACK *ppackOld,
                            int iPack, int cPacks)
{
    _ppack = ppack;
    _ppackOld = ppackOld;
    _iPack = iPack;
    _cPacks = cPacks;
    return (int)DoModal(hwndOwner, IDD_PACKREVIEW);
}

void CPackReviewDialog::_ShowPack()
{
    TCHAR szFormat[80];
    TCHAR szText[256];
    if (_cPacks > 1)
    {
        LoadString(g_hinst, IDS_PACK_IMPORTOF, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, _iPack + 1, _cPacks);
        SetWindowText(_hwnd, szText);
    }

    LoadString(g_hinst, IDS_PACK_BYLINE, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, _ppack->szName, _ppack->szVersion,
              _ppack->szAuthor[0] ? _ppack->szAuthor : SZ_NOAUTHOR);
    SetDlgItemText(_hwnd, IDC_PACKTITLE, szText);

    LoadString(g_hinst, IDS_PACK_NODESC, szText, ARRAYSIZE(szText));
    SetDlgItemText(_hwnd, IDC_PACKDESC, _ppack->szDescription[0] ? _ppack->szDescription : szText);
}

// What happens to the version that the user has.  The id doesn't prove anything, anybody
// can copy it, so also say it if the author is somebody else.
void CPackReviewDialog::_ShowOldPack()
{
    TCHAR szFormat[256];
    TCHAR szText[512];
    if (!_ppackOld)
    {
        LoadString(g_hinst, IDS_PACK_ISNEW, szText, ARRAYSIZE(szText));
        SetDlgItemText(_hwnd, IDC_PACKQUESTION, szText);

        // The other button goes where this one would be
        HWND hwndBoth = GetDlgItem(_hwnd, IDNO);
        RECT rc;
        GetWindowRect(hwndBoth, &rc);
        MapWindowPoints(NULL, _hwnd, (LPPOINT)&rc, 2);
        ShowWindow(hwndBoth, SW_HIDE);
        SetWindowRect(GetDlgItem(_hwnd, IDOK), &rc);
        return;
    }

    int iCompare = StrCmpLogicalW(_ppack->szVersion, _ppackOld->szVersion);
    LoadString(g_hinst, (iCompare > 0) ? IDS_PACK_ISNEWER : (iCompare < 0) ? IDS_PACK_ISOLDER :
                                                                            IDS_PACK_ISSAME,
               szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, _ppackOld->szVersion);

    if (StrCmp(_ppack->szAuthor, _ppackOld->szAuthor) != 0)
    {
        TCHAR szAuthor[256];
        LoadString(g_hinst, IDS_PACK_OTHERAUTHOR, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szAuthor, ARRAYSIZE(szAuthor), szFormat,
                  _ppackOld->szAuthor[0] ? _ppackOld->szAuthor : SZ_NOAUTHOR);
        StrCatBuff(szText, szAuthor, ARRAYSIZE(szText));
    }
    SetDlgItemText(_hwnd, IDC_PACKQUESTION, szText);

    LoadString(g_hinst, (iCompare > 0) ? IDS_UPGRADE : IDS_REPLACE, szText, ARRAYSIZE(szText));
    SetDlgItemText(_hwnd, IDOK, szText);
}

void CPackReviewDialog::_AddMod(const PACKMOD *ppm, UINT idsStatus)
{
    // The title in the file can be anything, so only use it if there is no other one
    int iMod = g_library.FindId(ppm->pszId);
    const MODINFO *pmod = (iMod >= 0) ? g_library.GetMod(iMod)->pmod : g_catalog.Find(ppm->pszId);

    TCHAR szFrom[40];
    TCHAR szStatus[40];
    BOOL fLocal = ModInfo_IsLocal(ppm->pszId);
    szFrom[0] = TEXT('\0');
    if (!fLocal || ppm->src.pch)
    {
        LoadString(g_hinst, fLocal ? IDS_PACK_FROMFILE : IDS_PACK_FROMWEB, szFrom, ARRAYSIZE(szFrom));
    }
    if (!idsStatus)
    {
        idsStatus = (iMod >= 0) ? IDS_STATE_INSTALLED : IDS_PACK_NOTINSTALLED;
    }
    LoadString(g_hinst, idsStatus, szStatus, ARRAYSIZE(szStatus));

    const LPCTSTR rgpsz[] = { pmod ? pmod->pszTitle : ppm->pszTitle, szFrom, szStatus };
    HWND hwndList = GetDlgItem(_hwnd, IDC_PACKMODS);
    ListView_AddRow(hwndList, ListView_GetItemCount(hwndList), II_MOD, (LPARAM)ppm, rgpsz, ARRAYSIZE(rgpsz));
}

static BOOL _IsInPack(const MODPACK *ppack, LPCTSTR pszId)
{
    return Pack_FindMod(ppack->hdpaMods, pszId) >= 0 || Pack_FindMod(ppack->hdpaMissing, pszId) >= 0;
}

void CPackReviewDialog::_FillMods()
{
    // n.b. all of them are in hdpaMissing, nobody has looked for them yet
    for (int i = 0; i < DPA_GetPtrCount(_ppack->hdpaMissing); i++)
    {
        const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(_ppack->hdpaMissing, i);
        _AddMod(ppm, (_ppackOld && !_IsInPack(_ppackOld, ppm->pszId)) ? IDS_PACK_ADDED : 0);
    }

    if (_ppackOld)
    {
        const HDPA rghdpa[] = { _ppackOld->hdpaMods, _ppackOld->hdpaMissing };
        for (int i = 0; i < ARRAYSIZE(rghdpa); i++)
        {
            for (int j = 0; j < DPA_GetPtrCount(rghdpa[i]); j++)
            {
                const PACKMOD *ppm = (const PACKMOD *)DPA_GetPtr(rghdpa[i], j);
                if (!_IsInPack(_ppack, ppm->pszId))
                {
                    _AddMod(ppm, IDS_PACK_TAKENOUT);
                }
            }
        }
    }
}

void CPackReviewDialog::_OnInitDialog()
{
    _ShowPack();
    _ShowOldPack();

    static const struct
    {
        int     id;
        const COLUMNDEF *pcd;
        int     ccd;
    } c_rgLists[] =
    {
        { IDC_PACKMODS,     c_rgcdMods,     ARRAYSIZE(c_rgcdMods) },
        { IDC_PACKCHANGES,  c_rgcdSettings, ARRAYSIZE(c_rgcdSettings) },
    };
    for (int i = 0; i < ARRAYSIZE(c_rgLists); i++)
    {
        HWND hwndList = GetDlgItem(_hwnd, c_rgLists[i].id);
        ListView_SetExtendedListViewStyle(hwndList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER |
                                                    LVS_EX_LABELTIP);
        ListView_AddColumns(hwndList, c_rgLists[i].pcd, c_rgLists[i].ccd);
    }

    HWND hwndMods = GetDlgItem(_hwnd, IDC_PACKMODS);
    ListView_SetImageList(hwndMods, g_himlSmall, LVSIL_SMALL);
    _fLoading = TRUE;
    _FillMods();
    ListView_SetItemState(hwndMods, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    _fLoading = FALSE;
    _FillSettings();
    SetFocus(hwndMods);
}

// returns:
//      NULL if nothing is selected, and for one that is only in the old version
const PACKMOD *CPackReviewDialog::_GetSelectedMod()
{
    HWND hwndMods = GetDlgItem(_hwnd, IDC_PACKMODS);
    int iItem = ListView_GetNextItem(hwndMods, -1, LVNI_SELECTED);
    const PACKMOD *ppm = (iItem >= 0) ? (const PACKMOD *)ListView_GetParam(hwndMods, iItem) : NULL;
    return (ppm && DPA_GetPtrIndex(_ppack->hdpaMissing, ppm) >= 0) ? ppm : NULL;
}

// The ones that somebody should look at come first, and the ones that the user already has
// come last
void CPackReviewDialog::_FillSettings()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_PACKCHANGES);
    _fLoading = TRUE;
    SetWindowRedraw(hwndList, FALSE);
    ListView_DeleteAllItems(hwndList);

    const PACKMOD *ppm = _GetSelectedMod();
    if (ppm)
    {
        int iMod = g_library.FindId(ppm->pszId);
        const MODINFO *pmod = (iMod >= 0) ? g_library.GetMod(iMod)->pmod : NULL;
        CStoredValues storeYours;
        if (pmod)
        {
            Windhawk_ReadSettings(pmod, &storeYours);
        }

        int iItem = 0;
        for (int iPass = 0; iPass < 3; iPass++)
        {
            for (int i = 0; i < ppm->store.GetCount(); i++)
            {
                const STOREDVALUE *pval = ppm->store.GetValue(i);
                LPCTSTR pszYours = storeYours.Find(pval->szKey);
                int iOrder = SettingText_IsSuspicious(pval->pszValue) ? 0 :
                             (pszYours && StrCmp(pszYours, pval->pszValue) == 0) ? 2 : 1;
                if (iOrder != iPass)
                {
                    continue;
                }

                // There can be many with the same name if they are in a list, or in groups
                const MODSETTING *pss = pmod ? _FindSetting(pmod, pval->szKey) : NULL;
                TCHAR szName[CCH_SETTINGKEY + 128];
                StrCpyN(szName, pss ? pss->pszName : pval->szKey, ARRAYSIZE(szName));
                if (pss && (pss->iLevel > 0 || pss->iType == ST_LINES))
                {
                    wnsprintf(szName, ARRAYSIZE(szName), TEXT("%s (%s)"), pss->pszName, pval->szKey);
                }

                TCHAR szYours[MAX_PATH];
                TCHAR szPacks[MAX_PATH];
                _FormatValue(pss, &storeYours, pval->szKey, szYours, ARRAYSIZE(szYours));
                _FormatValue(pss, &ppm->store, pval->szKey, szPacks, ARRAYSIZE(szPacks));
                const LPCTSTR rgpsz[] = { szName, szYours, szPacks };
                ListView_AddRow(hwndList, iItem++, 0, (LPARAM)pval, rgpsz, ARRAYSIZE(rgpsz));
            }
        }
        ListView_SetItemState(hwndList, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }

    SetWindowRedraw(hwndList, TRUE);
    InvalidateRect(hwndList, NULL, TRUE);
    _fLoading = FALSE;
    _ShowValue();
}

// A list only shows the first 259 characters, and nobody should be able to hide something
// behind them
void CPackReviewDialog::_ShowValue()
{
    HWND hwndList = GetDlgItem(_hwnd, IDC_PACKCHANGES);
    int iItem = ListView_GetNextItem(hwndList, -1, LVNI_SELECTED);
    const STOREDVALUE *pval = (iItem >= 0) ? (const STOREDVALUE *)ListView_GetParam(hwndList, iItem) : NULL;
    _fAlert = pval && SettingText_IsSuspicious(pval->pszValue);
    SetDlgItemText(_hwnd, IDC_SETTINGVALUE, pval ? pval->pszValue : TEXT(""));
}

INT_PTR CPackReviewDialog::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return FALSE;       // _OnInitDialog has set the focus

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDOK:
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
        {
            LPNMHDR pnmh = (LPNMHDR)lParam;
            if (pnmh->code == NM_CUSTOMDRAW &&
                (pnmh->idFrom == IDC_PACKMODS || pnmh->idFrom == IDC_PACKCHANGES))
            {
                LPNMLVCUSTOMDRAW plvcd = (LPNMLVCUSTOMDRAW)lParam;
                BOOL fAlert = FALSE;
                if (plvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT && pnmh->idFrom == IDC_PACKMODS)
                {
                    const PACKMOD *ppm = (const PACKMOD *)plvcd->nmcd.lItemlParam;
                    fAlert = DPA_GetPtrIndex(_ppack->hdpaMissing, ppm) >= 0 && _HasSuspiciousSettings(ppm);
                }
                else if (plvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
                {
                    fAlert = SettingText_IsSuspicious(((const STOREDVALUE *)plvcd->nmcd.lItemlParam)->pszValue);
                }
                SetWindowLongPtr(hwnd, DWLP_MSGRESULT, ListView_DrawAlert(plvcd, fAlert));
                return TRUE;
            }

            if (pnmh->code == LVN_ITEMCHANGED && !_fLoading &&
                ((((LPNMLISTVIEW)lParam)->uNewState ^ ((LPNMLISTVIEW)lParam)->uOldState) & LVIS_SELECTED))
            {
                if (pnmh->idFrom == IDC_PACKMODS)
                {
                    _FillSettings();
                }
                else
                {
                    _ShowValue();
                }
            }
        }
        break;

    default:
        break;
    }
    return FALSE;
}
