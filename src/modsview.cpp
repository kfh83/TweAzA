#include "precomp.h"
#include "views.h"
#include "columns.h"
#include "library.h"
#include "packdlg.h"
#include "packrev.h"
#include "queue.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"
#include "versdlg.h"
#include "windhawk.h"

//
// Posted to ourselves when the user clicks a check box.  For a mod that can take
// it out of the list, which doesn't like to lose an item in the middle of its own
// notification.  For a modpack it can bring up a dialog.
//
#define MVM_ENABLEMOD       (WM_APP + 1)    // wParam = BOOL, lParam = const MODINFO *
#define MVM_ENABLEPACK      (WM_APP + 2)    // wParam = BOOL, lParam = const MODPACK *

#define CY_FOLDERSMIN       120     // at 96 DPI

// Posted by OnCatalogDone.  The search view is in the middle of something then, and
// this can bring up a dialog too.
#define MVM_INSTALLPACK     (WM_APP + 3)    // lParam = const MODPACK *

//
// Kinds of folders.  The lParam of a tree item is one of these in the low word,
// and the index of the modpack in the high word.
//
enum
{
    FOLDER_ALL = 0,
    FOLDER_ENABLED,
    FOLDER_DISABLED,
    FOLDER_UPDATES,
    FOLDER_LOCAL,
    FOLDER_DRAFTS,                  // these two have a list of their own, all the
    FOLDER_PACKS,                   // others show mods
    FOLDER_PACK
};

#define ICOL_VERSION        2       // index into c_rgcdMods

static const COLUMNDEF c_rgcdMods[] =
{
    { IDS_COL_TITLE,        270,    LVCFMT_LEFT },
    { IDS_COL_AUTHOR,       90,     LVCFMT_LEFT },
    { IDS_COL_VERSION,      100,    LVCFMT_LEFT },
    { IDS_COL_PROCESSES,    200,    LVCFMT_LEFT },
    { IDS_FACT_ARCHITECTURE, 80,    LVCFMT_LEFT,    TRUE },
    { IDS_FACT_IDENTIFIER,  170,    LVCFMT_LEFT,    TRUE },
};

// Indexes into c_rgcdPacks
#define ICOL_PACKAUTHOR     1
#define ICOL_PACKVERSION    2
#define ICOL_PACKMODS       3
#define ICOL_PACKSTATUS     4

static const COLUMNDEF c_rgcdPacks[] =
{
    { IDS_COL_TITLE,        270,    LVCFMT_LEFT },
    { IDS_COL_AUTHOR,       90,     LVCFMT_LEFT },
    { IDS_COL_VERSION,      60,     LVCFMT_LEFT },
    { IDS_COL_MODS,         60,     LVCFMT_RIGHT,   FALSE,  TRUE },
    { IDS_COL_STATUS,       110,    LVCFMT_LEFT },
};

#define ICOL_DRAFTMODIFIED  3       // index into c_rgcdDrafts

static const COLUMNDEF c_rgcdDrafts[] =
{
    { IDS_COL_TITLE,        270,    LVCFMT_LEFT },
    { IDS_COL_VERSION,      60,     LVCFMT_LEFT },
    { IDS_COL_STATUS,       170,    LVCFMT_LEFT },
    { IDS_COL_MODIFIED,     90,     LVCFMT_LEFT,    FALSE,  TRUE },
    { IDS_COL_AUTHOR,       90,     LVCFMT_LEFT,    TRUE },
};

CModsView::CModsView() : CSplitView(TEXT("Mods"), 200, 270), _hwndTree(NULL), _hwndList(NULL),
                         _hwndPackList(NULL), _hwndDraftList(NULL), _htiAll(NULL), _htiEnabled(NULL),
                         _htiDisabled(NULL), _htiUpdates(NULL), _htiLocal(NULL), _htiDrafts(NULL),
                         _htiPacks(NULL), _ppackInstall(NULL), _fLoading(TRUE)
{
    _szDraft[0] = TEXT('\0');
    _szSearch[0] = TEXT('\0');

    // n.b. OnLibraryChanged ends _fLoading, once all of the windows are there
}

static BOOL _IsPackOn(int iPack)
{
    int cMods = g_library.GetPackModCount(iPack);
    return cMods > 0 && g_library.GetPackEnabledCount(iPack) == cMods;
}

//****************************************************************************
//
//  Folders
//

HTREEITEM CModsView::_AddFolder(HTREEITEM htiParent, LPCTSTR pszText, int iFolder, int iIndex)
{
    TVINSERTSTRUCT tvis = { 0 };
    tvis.hParent             = htiParent;
    tvis.hInsertAfter        = TVI_LAST;
    tvis.item.mask           = TVIF_TEXT | TVIF_IMAGE | TVIF_SELECTEDIMAGE | TVIF_PARAM;
    tvis.item.pszText        = (LPTSTR)pszText;
    tvis.item.iImage         = II_FOLDER;
    tvis.item.iSelectedImage = II_FOLDEROPEN;
    tvis.item.lParam         = MAKELPARAM(iFolder, iIndex);

    return TreeView_InsertItem(_hwndTree, &tvis);
}

HTREEITEM CModsView::_AddFolderFromString(UINT ids, int iFolder)
{
    TCHAR szText[80];
    LoadString(g_hinst, ids, szText, ARRAYSIZE(szText));
    return _AddFolder(TVI_ROOT, szText, iFolder, 0);
}

void CModsView::_SetFolderText(HTREEITEM hti, LPCTSTR pszText)
{
    TVITEM tvi = { 0 };
    tvi.mask    = TVIF_HANDLE | TVIF_TEXT;
    tvi.hItem   = hti;
    tvi.pszText = (LPTSTR)pszText;
    TreeView_SetItem(_hwndTree, &tvi);
}

void CModsView::_UpdateCountFolder(HTREEITEM hti, UINT ids, int cMods)
{
    TCHAR szFormat[80];
    TCHAR szText[80];
    LoadString(g_hinst, ids, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, cMods);
    _SetFolderText(hti, szText);
}

BOOL CModsView::_CreateTree()
{
    _hwndTree = CreateControl(WC_TREEVIEW,
                              WS_VISIBLE | WS_TABSTOP | TVS_HASLINES | TVS_LINESATROOT |
                              TVS_HASBUTTONS | TVS_SHOWSELALWAYS,
                              0, _paneFolders.GetWindow(), IDC_TREE);
    if (!_hwndTree)
    {
        return FALSE;
    }

    TreeView_SetExtendedStyle(_hwndTree, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
    TreeView_SetImageList(_hwndTree, g_himlSmall, TVSIL_NORMAL);
    _UpdateTreeColors();

    // OnLibraryChanged fills in the numbers and the modpacks
    _htiAll = _AddFolderFromString(IDS_FOLDER_ALL, FOLDER_ALL);
    _htiEnabled = _AddFolderFromString(IDS_FOLDER_ENABLED, FOLDER_ENABLED);
    _htiDisabled = _AddFolderFromString(IDS_FOLDER_DISABLED, FOLDER_DISABLED);
    _htiUpdates = _AddFolderFromString(IDS_FOLDER_UPDATES, FOLDER_UPDATES);
    _htiLocal = _AddFolderFromString(IDS_FOLDER_LOCAL, FOLDER_LOCAL);
    _htiDrafts = _AddFolderFromString(IDS_FOLDER_DRAFTS, FOLDER_DRAFTS);
    _htiPacks = _AddFolderFromString(IDS_FOLDER_PACKS, FOLDER_PACKS);
    TreeView_SelectItem(_hwndTree, _htiAll);

    _paneFolders.SetChild(_hwndTree);
    return TRUE;
}

// n.b. -1 is for the system color, CLR_DEFAULT doesn't work for these two
void CModsView::_UpdateTreeColors()
{
    TreeView_SetBkColor(_hwndTree, g_skin.IsColorSet(SKC_LIST) ? g_skin.GetColor(SKC_LIST) : (COLORREF)-1);
    TreeView_SetTextColor(_hwndTree, g_skin.IsColorSet(SKC_LISTTEXT) ? g_skin.GetColor(SKC_LISTTEXT) :
                                                                       (COLORREF)-1);
}

LPARAM CModsView::_GetFolder(HTREEITEM hti)
{
    TVITEM tvi = { 0 };
    tvi.mask  = TVIF_HANDLE | TVIF_PARAM;
    tvi.hItem = hti;
    TreeView_GetItem(_hwndTree, &tvi);
    return tvi.lParam;
}

// FOLDER_* value of the one that is open
int CModsView::_GetFolderKind()
{
    return LOWORD(_GetFolder(TreeView_GetSelection(_hwndTree)));
}

BOOL CModsView::_IsShowingPacks()
{
    return _GetFolderKind() == FOLDER_PACKS;
}

BOOL CModsView::_IsShowingDrafts()
{
    return _GetFolderKind() == FOLDER_DRAFTS;
}

BOOL CModsView::_IsInFolder(const LIBRARYMOD *plm, LPARAM lParamFolder)
{
    switch (LOWORD(lParamFolder))
    {
    case FOLDER_ENABLED:
        return plm->fEnabled;

    case FOLDER_DISABLED:
        return !plm->fEnabled;

    case FOLDER_UPDATES:
        return g_library.HasUpdate(g_library.FindMod(plm->pmod));

    case FOLDER_LOCAL:
        return ModInfo_IsLocal(plm->pmod->pszId);

    case FOLDER_PACK:
        return g_library.IsInPack(HIWORD(lParamFolder), plm->pmod);

    default:
        return TRUE;
    }
}

// Whether it is in the folder, and the user hasn't searched for something else
BOOL CModsView::_IsInList(const LIBRARYMOD *plm, LPARAM lParamFolder)
{
    return _IsInFolder(plm, lParamFolder) && ModInfo_HasWords(plm->pmod, _szSearch);
}

HTREEITEM CModsView::_GetPackFolder(int iPack)
{
    HTREEITEM hti = TreeView_GetChild(_hwndTree, _htiPacks);
    while (iPack-- > 0)
    {
        hti = TreeView_GetNextSibling(_hwndTree, hti);
    }
    return hti;
}

//***   CModsView::_UpdatePackFolders
// NOTES
//  The items are in the same order as the modpacks, so it is enough to get the
//  number of them right.  If the selected modpack has been deleted, that selects
//  the one that took its place.
void CModsView::_UpdatePackFolders()
{
    HTREEITEM hti = TreeView_GetChild(_hwndTree, _htiPacks);

    for (int i = 0; i < g_library.GetPackCount(); i++)
    {
        TCHAR szFormat[40];
        TCHAR szText[120];
        LoadString(g_hinst, IDS_FOLDER_PACK, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat,
                  g_library.GetPack(i)->szName, g_library.GetPackModCount(i));

        if (hti)
        {
            _SetFolderText(hti, szText);
        }
        else
        {
            hti = _AddFolder(_htiPacks, szText, FOLDER_PACK, i);
            TreeView_Expand(_hwndTree, _htiPacks, TVE_EXPAND);
        }
        hti = TreeView_GetNextSibling(_hwndTree, hti);
    }

    while (hti)
    {
        HTREEITEM htiNext = TreeView_GetNextSibling(_hwndTree, hti);
        TreeView_DeleteItem(_hwndTree, hti);
        hti = htiNext;
    }
}

int CModsView::GetUpdateCount() const
{
    int cUpdates = 0;
    for (int i = 0; i < g_library.GetModCount(); i++)
    {
        if (g_library.HasUpdate(i))
        {
            cUpdates++;
        }
    }
    return cUpdates;
}

BOOL CModsView::IsModHeld()
{
    int iMod = _GetSelectedMod();
    return iMod >= 0 && g_library.GetMod(iMod)->fHeld;
}

void CModsView::_EnableMod(int iMod, BOOL fEnable)
{
    LPCTSTR pszBlocked = g_library.GetMod(iMod)->pmod->pszBlocked;
    g_library.EnableMod(iMod, fEnable);     // n.b. this also puts the check box back
    if (fEnable && pszBlocked)
    {
        ShowMessage(_hwnd, IDS_MODBLOCKED, pszBlocked);
    }
}

void CModsView::UpdateAll()
{
    for (int i = 0; i < g_library.GetModCount(); i++)
    {
        if (g_library.HasUpdate(i))
        {
            g_queue.Add(g_catalog.Find(g_library.GetMod(i)->pmod->pszId), TRUE);
        }
    }
}

void CModsView::_UpdateCounts()
{
    int cMods = g_library.GetModCount();
    int cEnabled = g_library.GetEnabledCount();
    int cLocal = 0;
    for (int i = 0; i < cMods; i++)
    {
        if (ModInfo_IsLocal(g_library.GetMod(i)->pmod->pszId))
        {
            cLocal++;
        }
    }

    _UpdateCountFolder(_htiAll, IDS_FOLDER_ALL, cMods);
    _UpdateCountFolder(_htiEnabled, IDS_FOLDER_ENABLED, cEnabled);
    _UpdateCountFolder(_htiDisabled, IDS_FOLDER_DISABLED, cMods - cEnabled);
    _UpdateCountFolder(_htiLocal, IDS_FOLDER_LOCAL, cLocal);
    _UpdateCountFolder(_htiDrafts, IDS_FOLDER_DRAFTS, Drafts_GetCount());

    // n.b. there is no number in the text as long as nobody knows it
    _UpdateCountFolder(_htiUpdates,
                       g_catalog.IsLoaded() ? IDS_FOLDER_UPDATES : IDS_FOLDER_UPDATESUNKNOWN,
                       GetUpdateCount());
}

//****************************************************************************
//
//  Modpacks
//

// returns:
//      index of the modpack whose folder is open, or that is selected in the
//      list of modpacks.  -1 if there is none.
int CModsView::_GetSelectedPack()
{
    LPARAM lParam = _GetFolder(TreeView_GetSelection(_hwndTree));

    switch (LOWORD(lParam))
    {
    case FOLDER_PACK:
        return HIWORD(lParam);

    case FOLDER_PACKS:
        return _GetPackOfItem(ListView_GetNextItem(_hwndPackList, -1, LVNI_SELECTED));

    default:
        return -1;
    }
}

// returns:
//      index of the modpack in a row of the list, which can have another order.  -1 if
//      there is no such row.
int CModsView::_GetPackOfItem(int iItem)
{
    if (iItem >= 0)
    {
        LPARAM lParam = ListView_GetParam(_hwndPackList, iItem);
        for (int i = g_library.GetPackCount() - 1; i >= 0; i--)
        {
            if ((LPARAM)g_library.GetPack(i) == lParam)
            {
                return i;
            }
        }
    }
    return -1;
}

//***   CModsView::_UpdatePackList
// NOTES
//  The rows are only added again if there are different ones than before, or if one has
//  another name.  Nothing else moves them, o.w. a row could run away from the mouse when
//  somebody clicks its check box.
void CModsView::_UpdatePackList()
{
    int cPacks = g_library.GetPackCount();

    BOOL fCurrent = (ListView_GetItemCount(_hwndPackList) == cPacks);
    for (int i = 0; i < cPacks && fCurrent; i++)
    {
        TCHAR szName[80];
        int iItem = ListView_FindParam(_hwndPackList, (LPARAM)g_library.GetPack(i));
        szName[0] = TEXT('\0');
        ListView_GetItemText(_hwndPackList, iItem, 0, szName, ARRAYSIZE(szName));
        fCurrent = (iItem >= 0 && StrCmp(szName, g_library.GetPack(i)->szName) == 0);
    }

    LISTSELECTION ls = { 0 };
    if (!fCurrent)
    {
        ListView_BeginFill(_hwndPackList, &ls);
        for (int i = 0; i < cPacks; i++)
        {
            LPCTSTR pszName = g_library.GetPack(i)->szName;
            ListView_AddRow(_hwndPackList, i, II_FOLDER, (LPARAM)g_library.GetPack(i), &pszName, 1);
        }
    }

    for (int i = 0; i < cPacks; i++)
    {
        int iItem = ListView_FindParam(_hwndPackList, (LPARAM)g_library.GetPack(i));
        int cMods = g_library.GetPackModCount(i);
        int cEnabled = g_library.GetPackEnabledCount(i);
        UINT idsStatus = IDS_PACK_PARTLYON;
        if (cMods == 0)
        {
            idsStatus = (g_library.GetMissingCount(i) > 0) ? IDS_PACK_NOTINSTALLED : IDS_PACK_EMPTY;
        }
        else if (cEnabled == 0)
        {
            idsStatus = IDS_PACK_OFF;
        }
        else if (cEnabled == cMods)
        {
            idsStatus = (g_library.GetPackModifiedCount(i) > 0) ? IDS_PACK_ONMODIFIED : IDS_PACK_ON;
        }

        ListView_SetItemText(_hwndPackList, iItem, ICOL_PACKAUTHOR, (LPTSTR)g_library.GetPack(i)->szAuthor);
        ListView_SetItemText(_hwndPackList, iItem, ICOL_PACKVERSION, (LPTSTR)g_library.GetPack(i)->szVersion);

        TCHAR szFormat[40];
        TCHAR szText[40];
        wnsprintf(szText, ARRAYSIZE(szText), TEXT("%d"), cMods);
        ListView_SetItemText(_hwndPackList, iItem, ICOL_PACKMODS, szText);

        // n.b. only IDS_PACK_PARTLYON has something to format
        LoadString(g_hinst, idsStatus, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, cEnabled, cMods);
        ListView_SetItemText(_hwndPackList, iItem, ICOL_PACKSTATUS, szText);

        // There is nothing to turn on in an empty one
        ListView_ShowCheckBox(_hwndPackList, iItem, cMods > 0);
        if (cMods > 0)
        {
            ListView_SetCheckState(_hwndPackList, iItem, _IsPackOn(i));
        }
    }

    if (!fCurrent)
    {
        ListColumns_Sort(_hwndPackList);
        ListView_EndFill(_hwndPackList, &ls);
    }
}

void CModsView::_EditPack(int iPack, const MODINFO *pmodFirst)
{
    CPackDialog dlg;
    int iPackNew = dlg.Show(GetAncestor(_hwnd, GA_ROOT), iPack, pmodFirst);
    if (iPack < 0 && iPackNew >= 0)
    {
        _ShowPack(iPackNew);
    }
}

// Selects a new one in the list with all the others
void CModsView::_ShowPack(int iPack)
{
    TreeView_SelectItem(_hwndTree, _htiPacks);
    int iItem = ListView_FindParam(_hwndPackList, (LPARAM)g_library.GetPack(iPack));
    ListView_SetItemState(_hwndPackList, iItem, LVIS_SELECTED | LVIS_FOCUSED,
                          LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(_hwndPackList, iItem, FALSE);
    SetFocus(_hwndPackList);
}

// This doesn't turn anything on.  The settings in the modpacks are up to
// _AskForPackSettings, same as for the ones that the user has made.  If the user has
// another version of one of them, he can choose to upgrade that.
void CModsView::ImportPacks(LPCTSTR pszPath)
{
    HDPA hdpaPacks = Pack_Import(_hwnd, pszPath);
    if (!hdpaPacks)
    {
        return;
    }

    int cPacks = DPA_GetPtrCount(hdpaPacks);
    int iPack = -1;
    BOOL fWasOn = FALSE;
    int iResult = IDOK;
    for (int i = 0; i < cPacks; i++)
    {
        // Cancel is for all that are left
        MODPACK *ppack = (MODPACK *)DPA_GetPtr(hdpaPacks, i);
        int iOld = g_library.FindPack(ppack->szId);
        if (iResult != IDCANCEL)
        {
            CPackReviewDialog dlg;
            iResult = dlg.Show(GetAncestor(_hwnd, GA_ROOT), ppack, g_library.GetPack(iOld), i, cPacks);
        }

        if (iResult == IDOK && iOld >= 0)
        {
            fWasOn = _IsPackOn(iOld);
            g_library.UpgradePack(iOld, ppack);
            iPack = iOld;
        }
        else if (iResult == IDOK || iResult == IDNO)
        {
            fWasOn = FALSE;
            iPack = g_library.AddPack(ppack);
        }
        else
        {
            Pack_Free(ppack);
        }
    }
    DPA_Destroy(hdpaPacks);
    if (iPack < 0)
    {
        return;
    }
    _ShowPack(iPack);

    // There is only more than one if somebody has shared all of Modpacks.json.  That
    // could be a lot of mods, so they can do it one by one.
    if (cPacks == 1)
    {
        // One that is in use should get its new settings now, nobody will turn it on again
        if (fWasOn)
        {
            _AskForPackSettings(iPack);
        }
        _InstallMissing(iPack);
    }
}

void CModsView::_DeleteSelectedPack()
{
    int iPack = _GetSelectedPack();
    if (iPack >= 0 && ConfirmAction(_hwnd, IDS_CONFIRMDELETEPACK, g_library.GetPack(iPack)->szName))
    {
        g_library.DeletePack(iPack);
    }
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Gives the settings in a modpack to its mods.  If any of them
//               have other settings now, the user gets to decide.  This is the
//               only place where a modpack can replace somebody's settings.
//
// PARAMETERS:   1. iPack - the modpack
//
// RETURN:       FALSE if the user has canceled, or if they can't be saved.
//-----------------------------------------------------------------------------
BOOL CModsView::_AskForPackSettings(int iPack)
{
    if (g_library.GetPackModifiedCount(iPack) > 0)
    {
        CPackSettingsDialog dlg;
        switch (dlg.Show(GetAncestor(_hwnd, GA_ROOT), iPack))
        {
        case IDYES:
            // Don't turn it on with the wrong settings
            return g_library.UsePackSettings(iPack);

        case IDNO:
            break;

        default:
            return FALSE;
        }
    }
    return TRUE;
}

// Turning off the other mods can't be undone, nobody remembers which ones were
// on.  Only asks if there are any.
BOOL CModsView::_ConfirmEnableOnly(int iPack)
{
    for (int i = 0; i < g_library.GetModCount(); i++)
    {
        const LIBRARYMOD *plm = g_library.GetMod(i);
        if (plm->fEnabled && !g_library.IsInPack(iPack, plm->pmod))
        {
            return ConfirmAction(_hwnd, IDS_CONFIRMENABLEONLY, g_library.GetPack(iPack)->szName);
        }
    }
    return TRUE;
}

// fOnly also turns off all mods that are not in it
void CModsView::_TurnPackOn(int iPack, BOOL fOnly)
{
    if (fOnly && !_ConfirmEnableOnly(iPack))
    {
        return;
    }

    if (!_AskForPackSettings(iPack))
    {
        // Put the check box back
        OnLibraryChanged();
    }
    else if (fOnly)
    {
        g_library.EnableOnlyPack(iPack);
    }
    else
    {
        g_library.EnablePack(iPack, TRUE);
    }
}

//-----------------------------------------------------------------------------
// DESCRIPTION:  Lets the user choose which of the missing mods in a modpack to
//               install.  They come with their default settings, the ones from the
//               modpack are up to _AskForPackSettings.
//
// PARAMETERS:   1. iPack - the modpack
//
// RETURN:       None.
//-----------------------------------------------------------------------------
void CModsView::_InstallMissing(int iPack)
{
    for (int i = 0; i < g_library.GetMissingCount(iPack) && !g_catalog.IsLoaded(); i++)
    {
        if (!ModInfo_IsLocal(g_library.GetMissing(iPack, i)->pszId))
        {
            // OnCatalogDone goes on with it
            _ppackInstall = g_library.GetPack(iPack);
            SendCommand(_hwnd, IDM_TOOLS_CHECKUPDATES);
            return;
        }
    }
    _InstallWithCatalog(iPack);
}

// The catalog is there now, unless it can't be downloaded or nobody needs it
void CModsView::_InstallWithCatalog(int iPack)
{
    CPackInstallDialog dlg;
    dlg.Show(GetAncestor(_hwnd, GA_ROOT), g_library.GetPack(iPack));
}

void CModsView::OnCatalogDone()
{
    if (_ppackInstall)
    {
        PostMessage(_hwnd, MVM_INSTALLPACK, 0, (LPARAM)_ppackInstall);
        _ppackInstall = NULL;
    }
}

//****************************************************************************
//
//  Drafts
//

// returns:
//      NULL if another folder is open, or nothing is selected
const DRAFT *CModsView::_GetSelectedDraft()
{
    int iItem = _IsShowingDrafts() ? ListView_GetNextItem(_hwndDraftList, -1, LVNI_SELECTED) : -1;
    return (iItem >= 0) ? (const DRAFT *)ListView_GetParam(_hwndDraftList, iItem) : NULL;
}

// For the headers.  n.b. the text only has the date, without the time.
static BOOL _CompareDrafts(LPARAM lParam1, LPARAM lParam2, int iColumn, int *piResult)
{
    if (iColumn != ICOL_DRAFTMODIFIED)
    {
        return FALSE;
    }
    *piResult = CompareFileTime(&((const DRAFT *)lParam1)->ftChanged, &((const DRAFT *)lParam2)->ftChanged);
    return TRUE;
}

//***   CModsView::_UpdateDraftList
// NOTES
//  The drafts that are in the list may be gone already, so don't look at them.
void CModsView::_UpdateDraftList()
{
    int iSelected = ListView_GetNextItem(_hwndDraftList, -1, LVNI_SELECTED);
    const DRAFT *pdSelected = NULL;
    SetWindowRedraw(_hwndDraftList, FALSE);
    ListView_DeleteAllItems(_hwndDraftList);
    for (int i = 0; i < Drafts_GetCount(); i++)
    {
        const DRAFT *pd = Drafts_Get(i);
        TCHAR szStatus[80];
        TCHAR szDate[80];
        ULARGE_INTEGER uli = { pd->ftChanged.dwLowDateTime, pd->ftChanged.dwHighDateTime };
        LoadString(g_hinst, pd->fInstalled ? IDS_DRAFT_CHANGED : IDS_DRAFT_NEW, szStatus, ARRAYSIZE(szStatus));

        // n.b. it wants to have ms since 1970
        FormatDate((double)(uli.QuadPart / 10000) - 11644473600000.0, szDate, ARRAYSIZE(szDate));
        const LPCTSTR rgpsz[] =
        {
            pd->mod.pszTitle, pd->mod.pszVersion, szStatus, szDate, pd->mod.pszAuthor
        };
        ListView_AddRow(_hwndDraftList, i, II_MOD, (LPARAM)pd, rgpsz, ARRAYSIZE(rgpsz));
        if (StrCmpI(pd->szPath, _szDraft) == 0)
        {
            pdSelected = pd;
        }
    }
    ListColumns_Sort(_hwndDraftList);
    if (pdSelected)
    {
        iSelected = ListView_FindParam(_hwndDraftList, (LPARAM)pdSelected);
    }

    int cItems = ListView_GetItemCount(_hwndDraftList);
    if (cItems > 0)
    {
        iSelected = min(max(iSelected, 0), cItems - 1);
        ListView_SetItemState(_hwndDraftList, iSelected, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(_hwndDraftList, iSelected, FALSE);
        StrCpyN(_szDraft, ((const DRAFT *)ListView_GetParam(_hwndDraftList, iSelected))->szPath,
                ARRAYSIZE(_szDraft));
    }
    SetWindowRedraw(_hwndDraftList, TRUE);
    InvalidateRect(_hwndDraftList, NULL, TRUE);
}

void CModsView::RefreshDrafts()
{
    if (Drafts_Refresh(FALSE))
    {
        if (_IsShowingDrafts())
        {
            _fLoading = TRUE;
            _UpdateList(FALSE);
            _fLoading = FALSE;
        }
        _UpdateCounts();
    }
}

void CModsView::ShowDraft(LPCTSTR pszPath)
{
    // The list selects it if it is filled in now, but it may be there already
    StrCpyN(_szDraft, pszPath, ARRAYSIZE(_szDraft));
    RefreshDrafts();
    TreeView_SelectItem(_hwndTree, _htiDrafts);
    for (int i = 0; i < Drafts_GetCount(); i++)
    {
        if (StrCmpI(Drafts_Get(i)->szPath, pszPath) == 0)
        {
            int iItem = ListView_FindParam(_hwndDraftList, (LPARAM)Drafts_Get(i));
            ListView_SetItemState(_hwndDraftList, iItem, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
            ListView_EnsureVisible(_hwndDraftList, iItem, FALSE);
        }
    }
    SetFocus(_hwndDraftList);
}

void CModsView::_DeleteSelectedDraft()
{
    const DRAFT *pd = _GetSelectedDraft();
    if (pd)
    {
        Editor_DeleteDraft(_hwnd, pd);
        RefreshDrafts();
        SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
    }
}

//****************************************************************************
//
//  Shortcut menus
//

// Position of the Modpacks submenu in IDR_MODMENU
#define IPOS_MODPACKS       2

// Changes IDR_MODMENU to go with the selected mod
void CModsView::_FillModMenu(HMENU hmenu)
{
    const LIBRARYMOD *plm = g_library.GetMod(_GetSelectedMod());

    TCHAR szText[80];
    LoadString(g_hinst, plm->fEnabled ? IDS_DISABLE : IDS_ENABLE, szText, ARRAYSIZE(szText));
    ModifyMenu(hmenu, IDM_MOD_TOGGLE, MF_BYCOMMAND | MF_STRING, IDM_MOD_TOGGLE, szText);

    if (ModInfo_IsLocal(plm->pmod->pszId))
    {
        DeleteMenu(hmenu, IDM_MOD_FORK, MF_BYCOMMAND);
        DeleteMenu(hmenu, IDM_MOD_VERSIONS, MF_BYCOMMAND);
        DeleteMenu(hmenu, IDM_MOD_HOLD, MF_BYCOMMAND);
    }
    else
    {
        DeleteMenu(hmenu, IDM_MOD_EDIT, MF_BYCOMMAND);
    }
    if (!v_IsCommandEnabled(IDM_MOD_COMPILE))
    {
        DeleteMenu(hmenu, IDM_MOD_COMPILE, MF_BYCOMMAND);
    }

    // All of the modpacks go in front of the command for a new one, with a
    // check mark on the ones that have the mod
    HMENU hmenuPacks = GetSubMenu(hmenu, IPOS_MODPACKS);
    int cPacks = min(g_library.GetPackCount(), IDM_PACK_LAST - IDM_PACK_FIRST + 1);
    for (int i = 0; i < cPacks; i++)
    {
        TCHAR szName[2 * ARRAYSIZE(g_library.GetPack(i)->szName)];
        EscapeAmpersands(g_library.GetPack(i)->szName, szName, ARRAYSIZE(szName));

        UINT uFlags = g_library.IsInPack(i, plm->pmod) ? MF_CHECKED : MF_UNCHECKED;
        InsertMenu(hmenuPacks, i, MF_BYPOSITION | MF_STRING | uFlags, IDM_PACK_FIRST + i, szName);
    }
    if (cPacks > 0)
    {
        InsertMenu(hmenuPacks, cPacks, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
    }
}

BOOL CModsView::v_OnContextMenu(HWND hwndFrom, POINT pt)
{
    // This one is for everything that is not a mod or a modpack
    UINT idMenu = IDR_FOLDERMENU;

    if (hwndFrom == _hwndTree)
    {
        HTREEITEM hti;
        if (pt.x == -1 && pt.y == -1)
        {
            RECT rc;
            hti = TreeView_GetSelection(_hwndTree);
            TreeView_GetItemRect(_hwndTree, hti, &rc, TRUE);
            pt.x = rc.left;
            pt.y = rc.bottom;
            ClientToScreen(_hwndTree, &pt);
        }
        else
        {
            TVHITTESTINFO tvhti = { 0 };
            tvhti.pt = pt;
            ScreenToClient(_hwndTree, &tvhti.pt);
            hti = TreeView_HitTest(_hwndTree, &tvhti);
        }

        if (hti)
        {
            TreeView_SelectItem(_hwndTree, hti);
            if (LOWORD(_GetFolder(hti)) == FOLDER_PACK)
            {
                idMenu = IDR_PACKMENU;
            }
        }
    }
    else if (hwndFrom == _hwndList)
    {
        if (ListView_GetContextItem(_hwndList, &pt) >= 0)
        {
            idMenu = IDR_MODMENU;
        }
    }
    else if (hwndFrom == _hwndDraftList)
    {
        if (ListView_GetContextItem(_hwndDraftList, &pt) >= 0)
        {
            idMenu = IDR_DRAFTMENU;
        }
    }
    else if (hwndFrom == _hwndPackList)
    {
        if (ListView_GetContextItem(_hwndPackList, &pt) >= 0)
        {
            idMenu = IDR_PACKMENU;
        }
    }
    else
    {
        return FALSE;
    }

    HMENU hmenu = LoadMenu(g_hinst, MAKEINTRESOURCE(idMenu));
    HMENU hmenuPopup = GetSubMenu(hmenu, 0);
    if (idMenu == IDR_MODMENU)
    {
        _FillModMenu(hmenuPopup);
    }
    else if (idMenu == IDR_DRAFTMENU)
    {
        // Same as a double click
        SetMenuDefaultItem(hmenuPopup, IDM_MOD_EDIT, FALSE);
    }
    else if (idMenu == IDR_PACKMENU)
    {
        if (hwndFrom == _hwndTree)
        {
            // It is open already, take out Open and the separator below it
            DeleteMenu(hmenuPopup, 0, MF_BYPOSITION);
            DeleteMenu(hmenuPopup, 0, MF_BYPOSITION);
        }
        else
        {
            // Same as a double click
            SetMenuDefaultItem(hmenuPopup, IDM_PACK_OPEN, FALSE);
        }
    }

    ShowContextMenu(_hwnd, hmenu, pt);
    return TRUE;
}

//****************************************************************************
//
//  Mods
//

BOOL CModsView::v_OnCreate()
{
    if (!_paneFolders.Create(_hwnd, IDS_FOLDERS, IDM_VIEW_LEFTPANE) || !_CreateTree())
    {
        return FALSE;
    }

    if (!_paneList.Create(_hwnd, 0, 0))
    {
        return FALSE;
    }
    _hwndList = CreateReportView(_paneList.GetWindow(), IDC_LIST, LVS_EX_CHECKBOXES,
                                 c_rgcdMods, ARRAYSIZE(c_rgcdMods), SZ_OPTMODCOLUMNS);
    _hwndPackList = CreateReportView(_paneList.GetWindow(), IDC_PACKLIST, LVS_EX_CHECKBOXES,
                                     c_rgcdPacks, ARRAYSIZE(c_rgcdPacks), SZ_OPTPACKCOLUMNS);
    _hwndDraftList = CreateReportView(_paneList.GetWindow(), IDC_DRAFTLIST, 0,
                                      c_rgcdDrafts, ARRAYSIZE(c_rgcdDrafts), SZ_OPTDRAFTCOLUMNS);
    if (!_hwndList || !_hwndPackList || !_hwndDraftList)
    {
        return FALSE;
    }
    ShowWindow(_hwndDraftList, SW_HIDE);
    ListView_SetImageList(_hwndDraftList, g_himlSmall, LVSIL_SMALL);
    ShowWindow(_hwndPackList, SW_HIDE);
    _paneList.SetChild(_hwndList);
    ListView_SetImageList(_hwndList, g_himlSmall, LVSIL_SMALL);
    ListView_SetImageList(_hwndPackList, g_himlSmall, LVSIL_SMALL);

    // The library has its mods sorted by title too, but nobody has sorted the others
    ListColumns_EnableSort(_hwndList, NULL);
    ListColumns_SetSortColumn(_hwndList, 0);
    ListColumns_EnableSort(_hwndPackList, NULL);
    ListColumns_EnableSort(_hwndDraftList, _CompareDrafts);

    if (!_paneInfo.Create(_hwnd, IDS_MOREINFO, IDM_VIEW_MOREINFO) ||
        !_info.Create(_paneInfo.GetWindow(), TRUE))
    {
        return FALSE;
    }
    _paneInfo.SetChild(_info.GetWindow());

    if (!_CreateAd(ScaleX(CY_FOLDERSMIN)))
    {
        return FALSE;
    }

    _rghwndPane[SP_LEFT]   = _paneFolders.GetWindow();
    _rghwndPane[SP_TOP]    = _paneList.GetWindow();
    _rghwndPane[SP_BOTTOM] = _paneInfo.GetWindow();

    OnLibraryChanged();
    return TRUE;
}

// returns:
//      index of the selected mod in the library, or -1 if there is none
int CModsView::_GetSelectedMod()
{
    if (_IsShowingPacks() || _IsShowingDrafts())
    {
        return -1;
    }

    int iItem = ListView_GetNextItem(_hwndList, -1, LVNI_SELECTED);
    return (iItem >= 0) ? g_library.FindMod((const MODINFO *)ListView_GetParam(_hwndList, iItem)) : -1;
}

void CModsView::SelectMod(LPCTSTR pszId)
{
    if (_IsShowingDrafts())
    {
        TreeView_SelectItem(_hwndTree, _htiAll);
    }
    for (int i = ListView_GetItemCount(_hwndList) - 1; i >= 0 && !_IsShowingPacks(); i--)
    {
        if (StrCmp(((const MODINFO *)ListView_GetParam(_hwndList, i))->pszId, pszId) == 0)
        {
            ListView_SetItemState(_hwndList, i, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
            ListView_EnsureVisible(_hwndList, i, FALSE);
        }
    }
}

void CModsView::SetSearchText(LPCTSTR pszText)
{
    if (StrCmp(pszText, _szSearch) == 0)
    {
        return;
    }
    StrCpyN(_szSearch, pszText, ARRAYSIZE(_szSearch));

    if (_szSearch[0] && v_GetList() != _hwndList)
    {
        // There are no mods in here.  This also updates the list.
        TreeView_SelectItem(_hwndTree, _htiAll);
    }
    else
    {
        _fLoading = TRUE;
        _UpdateList(TRUE);
        _fLoading = FALSE;
        SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
    }
}

// Shows the mods that are in the selected folder.  The rows are only added
// again if there are different ones than before.
void CModsView::_UpdateModList(BOOL fNewFolder)
{
    LPARAM lParamFolder = _GetFolder(TreeView_GetSelection(_hwndTree));
    int cMods = g_library.GetModCount();
    int cItems = ListView_GetItemCount(_hwndList);
    int iItem = 0;
    BOOL fCurrent = TRUE;

    // An empty list says why, and that may be another reason now
    SendMessage(_hwndList, LVM_RESETEMPTYTEXT, 0, 0);

    for (int i = 0; i < cMods && fCurrent; i++)
    {
        if (_IsInList(g_library.GetMod(i), lParamFolder))
        {
            fCurrent = (ListView_FindParam(_hwndList, (LPARAM)g_library.GetMod(i)->pmod) >= 0);
            iItem++;
        }
    }

    if (!fCurrent || iItem != cItems)
    {
        LISTSELECTION ls;
        ListView_BeginFill(_hwndList, &ls);
        if (fNewFolder && ls.iItem >= 0)
        {
            // Start at the top if the folder doesn't have the same mod
            ls.iItem = 0;
        }

        iItem = 0;
        for (int i = 0; i < cMods; i++)
        {
            if (_IsInList(g_library.GetMod(i), lParamFolder))
            {
                const MODINFO *pmod = g_library.GetMod(i)->pmod;
                const LPCTSTR rgpsz[] =
                {
                    pmod->pszTitle, pmod->pszAuthor, pmod->pszVersion, pmod->pszProcesses,
                    pmod->pszArchitecture, pmod->pszId
                };
                ListView_AddRow(_hwndList, iItem++, II_MOD, (LPARAM)pmod, rgpsz, ARRAYSIZE(rgpsz));
            }
        }
        ListColumns_Sort(_hwndList);
        ListView_EndFill(_hwndList, &ls);

        // Coming from an empty folder
        if (_GetSelectedMod() < 0)
        {
            ListView_SetItemState(_hwndList, 0, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
        }
    }

    cItems = ListView_GetItemCount(_hwndList);
    for (int i = 0; i < cItems; i++)
    {
        int iMod = g_library.FindMod((const MODINFO *)ListView_GetParam(_hwndList, i));
        const LIBRARYMOD *plm = g_library.GetMod(iMod);
        ListView_SetCheckState(_hwndList, i, plm->fEnabled);

        TCHAR szVersion[100];
        StrCpyN(szVersion, plm->pmod->pszVersion, ARRAYSIZE(szVersion));
        if (plm->pmod->pszBlocked || plm->fHeld)
        {
            TCHAR szFormat[40];
            LoadString(g_hinst, plm->pmod->pszBlocked ? IDS_VERSION_BLOCKED : IDS_VERSION_HELD,
                       szFormat, ARRAYSIZE(szFormat));
            wnsprintf(szVersion, ARRAYSIZE(szVersion), szFormat, plm->pmod->pszVersion);
        }
        ListView_SetItemText(_hwndList, i, ICOL_VERSION, szVersion);
    }
}

// More Info is about the selected mod or modpack
void CModsView::_UpdateInfo()
{
    int iMod = _GetSelectedMod();
    if (iMod >= 0)
    {
        _info.SetMod(g_library.GetMod(iMod)->pmod);
        return;
    }

    const DRAFT *pd = _GetSelectedDraft();
    if (pd)
    {
        _info.SetText(pd->mod.pszTitle, pd->mod.pszDescription);
        return;
    }

    int iPack = _IsShowingPacks() ? _GetSelectedPack() : -1;
    if (iPack < 0)
    {
        TCHAR szTitle[80];
        TCHAR szText[128];
        szTitle[0] = szText[0] = TEXT('\0');
        if (g_library.GetModCount() == 0 && Windhawk_GetStatus() == WHS_NOTINSTALLED)
        {
            LoadString(g_hinst, IDS_NOWINDHAWK, szTitle, ARRAYSIZE(szTitle));
            LoadString(g_hinst, IDS_NOWINDHAWKDESC, szText, ARRAYSIZE(szText));
        }
        _info.SetText(szTitle, szText);
        return;
    }

    // Who made it and what it is for, and then the titles of the mods in it, as
    // many as there is room for.  If some of them have been modified, only show
    // those.  The ones that are not installed come first, otherwise there might
    // not be any room for them.
    const MODPACK *ppack = g_library.GetPack(iPack);
    BOOL fModified = (g_library.GetPackModifiedCount(iPack) > 0);
    TCHAR szMods[2048];
    TCHAR szLabel[80];
    LoadString(g_hinst, IDS_PACK_VERSIONBY, szLabel, ARRAYSIZE(szLabel));
    wnsprintf(szMods, ARRAYSIZE(szMods), szLabel, ppack->szVersion,
              ppack->szAuthor[0] ? ppack->szAuthor : SZ_NOAUTHOR);
    if (ppack->szDescription[0])
    {
        StrCatBuff(szMods, TEXT("\r\n\r\n"), ARRAYSIZE(szMods));
        StrCatBuff(szMods, ppack->szDescription, ARRAYSIZE(szMods));
    }
    StrCatBuff(szMods, TEXT("\r\n\r\n"), ARRAYSIZE(szMods));
    int cMissing = g_library.GetMissingCount(iPack);
    if (cMissing > 0)
    {
        LoadString(g_hinst, IDS_PACK_MISSING, szLabel, ARRAYSIZE(szLabel));
        StrCatBuff(szMods, szLabel, ARRAYSIZE(szMods));
        for (int i = 0; i < cMissing; i++)
        {
            StrCatBuff(szMods, (i == 0) ? TEXT(" ") : TEXT(", "), ARRAYSIZE(szMods));
            StrCatBuff(szMods, g_library.GetMissing(iPack, i)->pszTitle, ARRAYSIZE(szMods));
        }
        StrCatBuff(szMods, TEXT("\r\n\r\n"), ARRAYSIZE(szMods));
    }
    LoadString(g_hinst, fModified ? IDS_PACK_CHANGED : IDS_PACK_MODS, szLabel, ARRAYSIZE(szLabel));
    StrCatBuff(szMods, szLabel, ARRAYSIZE(szMods));

    BOOL fFirst = TRUE;
    for (int i = 0; i < g_library.GetPackModCount(iPack); i++)
    {
        if (!fModified || g_library.IsPackModModified(iPack, i))
        {
            StrCatBuff(szMods, fFirst ? TEXT(" ") : TEXT(", "), ARRAYSIZE(szMods));
            StrCatBuff(szMods, g_library.GetPackMod(iPack, i)->pmod->pszTitle, ARRAYSIZE(szMods));
            fFirst = FALSE;
        }
    }
    _info.SetText(ppack->szName, szMods);
}

// Shows what is in the selected folder
void CModsView::_UpdateList(BOOL fNewFolder)
{
    HWND hwndShow = v_GetList();

    // n.b. only the list that is visible gets updated
    if (hwndShow == _hwndDraftList)
    {
        _UpdateDraftList();
    }
    else if (hwndShow == _hwndPackList)
    {
        _UpdatePackList();
        if (_GetSelectedPack() < 0)
        {
            ListView_SetItemState(_hwndPackList, 0, LVIS_SELECTED | LVIS_FOCUSED,
                                  LVIS_SELECTED | LVIS_FOCUSED);
        }
    }
    else
    {
        _UpdateModList(fNewFolder);
    }

    if (!(GetWindowStyle(hwndShow) & WS_VISIBLE))
    {
        const HWND rghwnd[] = { _hwndList, _hwndDraftList, _hwndPackList };
        _paneList.SetChild(hwndShow);
        ShowWindow(hwndShow, SW_SHOW);
        for (int i = 0; i < ARRAYSIZE(rghwnd); i++)
        {
            if (rghwnd[i] != hwndShow)
            {
                if (GetFocus() == rghwnd[i])
                {
                    SetFocus(hwndShow);
                }
                ShowWindow(rghwnd[i], SW_HIDE);
            }
        }
    }

    _UpdateInfo();
}

void CModsView::OnLibraryChanged()
{
    // n.b. the folders go first, the selected one decides what is in the list
    _fLoading = TRUE;
    Drafts_Refresh(TRUE);
    _UpdatePackFolders();
    _UpdateList(FALSE);
    _fLoading = FALSE;

    _UpdateCounts();
}

// This doesn't go through the queue, there is nothing to wait for
void CModsView::_RemoveSelectedMod()
{
    int iMod = _GetSelectedMod();
    if (iMod < 0)
    {
        return;
    }

    const MODINFO *pmod = g_library.GetMod(iMod)->pmod;
    if (ConfirmAction(_hwnd, ModInfo_IsLocal(pmod->pszId) ? IDS_CONFIRMREMOVELOCAL : IDS_CONFIRMREMOVE,
                      pmod->pszTitle))
    {
        // The focus may be on one of the settings, which are about to go away
        SetFocus(_hwndList);
        g_library.RemoveMod(iMod);
    }
}

void CModsView::v_GetStatusText(LPTSTR pszText, int cchText)
{
    TCHAR szFormat[80];
    if (_szSearch[0])
    {
        LoadString(g_hinst, IDS_STATUS_FOUND, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(pszText, cchText, szFormat, ListView_GetItemCount(_hwndList));
        return;
    }

    LoadString(g_hinst, g_library.IsModified() ? IDS_STATUS_MODSCHANGED : IDS_STATUS_MODS,
               szFormat, ARRAYSIZE(szFormat));
    wnsprintf(pszText, cchText, szFormat, g_library.GetEnabledCount(), g_library.GetModCount());
}

void CModsView::v_SetFocus()
{
    SetFocus(v_GetList());
}

HWND CModsView::v_GetList()
{
    return _IsShowingPacks() ? _hwndPackList : _IsShowingDrafts() ? _hwndDraftList : _hwndList;
}

BOOL CModsView::v_IsCommandEnabled(UINT idCmd)
{
    if (idCmd >= IDM_PACK_FIRST && idCmd <= IDM_PACK_LAST)
    {
        return _GetSelectedMod() >= 0 &&
               (int)(idCmd - IDM_PACK_FIRST) < g_library.GetPackCount();
    }

    int iPack = _GetSelectedPack();
    int iMod = _GetSelectedMod();
    const MODINFO *pmod = (iMod >= 0) ? g_library.GetMod(iMod)->pmod : NULL;

    switch (idCmd)
    {
    case IDM_MOD_TOGGLE:
    case IDM_PACK_NEWWITHMOD:
        return pmod != NULL;

    case IDM_MOD_REMOVE:
        return pmod || _GetSelectedDraft();

    case IDM_MOD_EDIT:
        return (pmod && pmod->psrc && ModInfo_IsLocal(pmod->pszId)) || _GetSelectedDraft();

    case IDM_MOD_FORK:
        return pmod && pmod->psrc && !ModInfo_IsLocal(pmod->pszId);

    case IDM_MOD_COMPILE:
        return (pmod && Drafts_Find(pmod->pszId)) || _GetSelectedDraft();

    case IDM_MOD_VERSIONS:
        return pmod && Versions_CanShow(pmod);

    case IDM_MOD_HOLD:
        return pmod && !ModInfo_IsLocal(pmod->pszId);

    case IDM_MOD_UPDATE:
        return pmod && g_library.HasUpdate(iMod);

    case IDM_PACK_INSTALL:
        return iPack >= 0 && g_library.GetMissingCount(iPack) > 0;

    case IDM_PACK_OPEN:
        return iPack >= 0 && _IsShowingPacks();

    case IDM_PACK_EDIT:
    case IDM_PACK_EXPORT:
    case IDM_PACK_DELETE:
        return iPack >= 0;

    case IDM_PACK_ENABLE:
        return iPack >= 0 && g_library.GetPackModCount(iPack) > 0 && !_IsPackOn(iPack);

    case IDM_PACK_DISABLE:
        return iPack >= 0 && g_library.GetPackEnabledCount(iPack) > 0;

    case IDM_PACK_ENABLEONLY:
        return iPack >= 0 && g_library.GetPackModCount(iPack) > 0;

    case IDM_PACK_UPDATE:
    case IDM_PACK_RESTORE:
        return iPack >= 0 && g_library.GetPackModifiedCount(iPack) > 0;

    default:
        return FALSE;
    }
}

BOOL CModsView::v_OnCommand(UINT idCmd)
{
    // The Modpacks submenu for a mod
    if (idCmd >= IDM_PACK_FIRST && idCmd <= IDM_PACK_LAST)
    {
        int iPack = idCmd - IDM_PACK_FIRST;
        const MODINFO *pmod = g_library.GetMod(_GetSelectedMod())->pmod;
        g_library.SetInPack(iPack, pmod, !g_library.IsInPack(iPack, pmod));
        return TRUE;
    }

    switch (idCmd)
    {
    case IDM_MOD_TOGGLE:
        {
            int iMod = _GetSelectedMod();
            _EnableMod(iMod, !g_library.GetMod(iMod)->fEnabled);
        }
        return TRUE;

    case IDM_MOD_REMOVE:
        if (_GetSelectedDraft())
        {
            _DeleteSelectedDraft();
        }
        else
        {
            _RemoveSelectedMod();
        }
        return TRUE;

    case IDM_MOD_EDIT:
        if (_GetSelectedDraft())
        {
            Editor_EditDraft(_hwnd, _GetSelectedDraft());
        }
        else
        {
            Editor_EditMod(_hwnd, g_library.GetMod(_GetSelectedMod())->pmod);
        }
        return TRUE;

    case IDM_MOD_FORK:
        {
            const MODINFO *pmod = g_library.GetMod(_GetSelectedMod())->pmod;
            Editor_ForkMod(_hwnd, pmod->pszId, pmod->psrc);
        }
        return TRUE;

    case IDM_MOD_COMPILE:
        {
            const DRAFT *pd = _GetSelectedDraft();
            Editor_CompileDraft(_hwnd, pd ? pd : Drafts_Find(g_library.GetMod(_GetSelectedMod())->pmod->pszId));
        }
        return TRUE;

    case IDM_MOD_VERSIONS:
        Versions_Show(_hwnd, g_library.GetMod(_GetSelectedMod())->pmod);
        return TRUE;

    case IDM_MOD_HOLD:
        g_library.HoldMod(_GetSelectedMod(), !IsModHeld());
        return TRUE;

    case IDM_MOD_UPDATE:
        g_queue.Add(g_catalog.Find(g_library.GetMod(_GetSelectedMod())->pmod->pszId), TRUE);
        return TRUE;

    case IDM_PACK_INSTALL:
        _InstallMissing(_GetSelectedPack());
        return TRUE;

    case IDM_PACK_NEW:
        _EditPack(-1, NULL);
        return TRUE;

    case IDM_PACK_NEWWITHMOD:
        _EditPack(-1, g_library.GetMod(_GetSelectedMod())->pmod);
        return TRUE;

    case IDM_PACK_IMPORT:
        ImportPacks(NULL);
        return TRUE;

    case IDM_PACK_EXPORT:
        Pack_Export(_hwnd, g_library.GetPack(_GetSelectedPack()));
        return TRUE;

    case IDM_PACK_EDIT:
        _EditPack(_GetSelectedPack(), NULL);
        return TRUE;

    case IDM_PACK_OPEN:
        TreeView_SelectItem(_hwndTree, _GetPackFolder(_GetSelectedPack()));
        return TRUE;

    case IDM_PACK_DELETE:
        _DeleteSelectedPack();
        return TRUE;

    case IDM_PACK_ENABLE:
    case IDM_PACK_ENABLEONLY:
        _TurnPackOn(_GetSelectedPack(), idCmd == IDM_PACK_ENABLEONLY);
        return TRUE;

    case IDM_PACK_DISABLE:
        g_library.EnablePack(_GetSelectedPack(), FALSE);
        return TRUE;

    case IDM_PACK_UPDATE:
        g_library.UpdatePack(_GetSelectedPack());
        return TRUE;

    case IDM_PACK_RESTORE:
        _AskForPackSettings(_GetSelectedPack());
        return TRUE;

    default:
        return FALSE;
    }
}

LRESULT CModsView::_OnTreeNotify(LPNMHDR pnmh)
{
    switch (pnmh->code)
    {
    case TVN_SELCHANGED:
        if (v_GetList() != _hwndList)
        {
            _szSearch[0] = TEXT('\0');
        }
        _fLoading = TRUE;
        _UpdateList(TRUE);
        _fLoading = FALSE;
        SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);

        if (TreeView_GetSelection(_hwndTree) == _htiUpdates && !g_catalog.IsLoaded())
        {
            SendCommand(_hwnd, IDM_TOOLS_CHECKUPDATES);
        }
        break;

    case TVN_KEYDOWN:
        // Only for a modpack itself, not for the folder with all of them
        if (((LPNMTVKEYDOWN)pnmh)->wVKey == VK_DELETE && !_IsShowingPacks())
        {
            _DeleteSelectedPack();
        }
        break;

    default:
        break;
    }

    return 0;
}

LRESULT CModsView::_OnPackListNotify(LPNMHDR pnmh)
{
    LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)pnmh;

    switch (pnmh->code)
    {
    case LVN_ITEMCHANGING:
        // The space bar would give empty modpacks a check box
        {
            int iPack = (pnmlv->uNewState & LVIS_STATEIMAGEMASK) ? _GetPackOfItem(pnmlv->iItem) : -1;
            return iPack >= 0 && g_library.GetPackModCount(iPack) == 0;
        }

    case NM_CUSTOMDRAW:
        return ListView_DrawBackground((LPNMLVCUSTOMDRAW)pnmh);

    case LVN_ITEMCHANGED:
        {
            UINT uChanged = pnmlv->uNewState ^ pnmlv->uOldState;

            if (uChanged & LVIS_STATEIMAGEMASK)
            {
                PostMessage(_hwnd, MVM_ENABLEPACK, ListView_IsChecked(_hwndPackList, pnmlv->iItem),
                            ListView_GetParam(_hwndPackList, pnmlv->iItem));
            }
            if (uChanged & LVIS_SELECTED)
            {
                _UpdateInfo();
                SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
            }
        }
        break;

    case NM_DBLCLK:
        {
            // Open its folder, unless it was the check box
            LVHITTESTINFO lvhti = { 0 };
            lvhti.pt = ((LPNMITEMACTIVATE)pnmh)->ptAction;
            int iPack = _GetPackOfItem(ListView_HitTest(_hwndPackList, &lvhti));
            if (iPack >= 0 && !(lvhti.flags & LVHT_ONITEMSTATEICON))
            {
                TreeView_SelectItem(_hwndTree, _GetPackFolder(iPack));
            }
        }
        break;

    case LVN_KEYDOWN:
        if (((LPNMLVKEYDOWN)pnmh)->wVKey == VK_DELETE)
        {
            _DeleteSelectedPack();
        }
        break;

    default:
        break;
    }

    return 0;
}

LRESULT CModsView::_OnDraftListNotify(LPNMHDR pnmh)
{
    switch (pnmh->code)
    {
    case NM_CUSTOMDRAW:
        return ListView_DrawBackground((LPNMLVCUSTOMDRAW)pnmh);

    case LVN_ITEMCHANGED:
        if ((((LPNMLISTVIEW)pnmh)->uNewState ^ ((LPNMLISTVIEW)pnmh)->uOldState) & LVIS_SELECTED)
        {
            if (_GetSelectedDraft())
            {
                StrCpyN(_szDraft, _GetSelectedDraft()->szPath, ARRAYSIZE(_szDraft));
            }
            _UpdateInfo();
            SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
        }
        break;

    case NM_DBLCLK:
        if (((LPNMITEMACTIVATE)pnmh)->iItem >= 0 && _GetSelectedDraft())
        {
            v_OnCommand(IDM_MOD_EDIT);
        }
        break;

    case LVN_KEYDOWN:
        if (((LPNMLVKEYDOWN)pnmh)->wVKey == VK_DELETE)
        {
            _DeleteSelectedDraft();
        }
        break;

    default:
        break;
    }
    return 0;
}

LRESULT CModsView::_OnListNotify(LPNMHDR pnmh)
{
    switch (pnmh->code)
    {
    case LVN_ITEMCHANGED:
        {
            LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)pnmh;
            UINT uChanged = pnmlv->uNewState ^ pnmlv->uOldState;

            if (uChanged & LVIS_SELECTED)
            {
                if (pnmlv->uNewState & LVIS_SELECTED)
                {
                    _UpdateInfo();
                }
                SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
            }
            if (uChanged & LVIS_STATEIMAGEMASK)
            {
                PostMessage(_hwnd, MVM_ENABLEMOD, ListView_IsChecked(_hwndList, pnmlv->iItem),
                            ListView_GetParam(_hwndList, pnmlv->iItem));
            }
        }
        break;

    case NM_CUSTOMDRAW:
        {
            LPNMLVCUSTOMDRAW plvcd = (LPNMLVCUSTOMDRAW)pnmh;

            if (plvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT &&
                !ListView_GetCheckState(_hwndList, (int)plvcd->nmcd.dwItemSpec))
            {
                // Dimmed, but the check box is what says that it is disabled
                plvcd->clrText = g_skin.GetColor(SKC_LISTGRAY);
            }
            return ListView_DrawBackground(plvcd);
        }

    case LVN_GETEMPTYMARKUP:
        if (_szSearch[0])
        {
            NMLVEMPTYMARKUP *pnmem = (NMLVEMPTYMARKUP *)pnmh;
            pnmem->dwFlags = EMF_CENTERED;
            LoadStringW(g_hinst, IDS_NORESULTS, pnmem->szMarkup, ARRAYSIZE(pnmem->szMarkup));
            return TRUE;
        }
        break;

    default:
        break;
    }

    return 0;
}

LRESULT CModsView::v_OnNotify(LPNMHDR pnmh)
{
    if (!_fLoading && pnmh->hwndFrom == _hwndTree)
    {
        return _OnTreeNotify(pnmh);
    }
    if (!_fLoading && pnmh->hwndFrom == _hwndList)
    {
        return _OnListNotify(pnmh);
    }
    if (!_fLoading && pnmh->hwndFrom == _hwndPackList)
    {
        return _OnPackListNotify(pnmh);
    }
    if (!_fLoading && pnmh->hwndFrom == _hwndDraftList)
    {
        return _OnDraftListNotify(pnmh);
    }
    return 0;
}

LRESULT CModsView::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_SYSCOLORCHANGE:
        _UpdateTreeColors();
        break;

    case MVM_ENABLEMOD:
        {
            // n.b. it may have been removed by now
            int iMod = g_library.FindMod((const MODINFO *)lParam);
            if (iMod >= 0)
            {
                _EnableMod(iMod, (BOOL)wParam);
            }
        }
        return 0;

    case MVM_INSTALLPACK:
        // n.b. it may have been deleted in the meantime
        for (int i = 0; i < g_library.GetPackCount(); i++)
        {
            const MODPACK *ppack = g_library.GetPack(i);
            if ((LPARAM)ppack == lParam)
            {
                // What came with the modpack doesn't need the catalog
                if (g_catalog.IsLoaded() || Pack_HasNewSources(ppack))
                {
                    _InstallWithCatalog(i);
                }
                else
                {
                    ShowMessage(_hwnd, IDS_PACK_NOCATALOG, NULL);
                }
                break;
            }
        }
        return 0;

    case MVM_ENABLEPACK:
        for (int i = 0; i < g_library.GetPackCount(); i++)
        {
            if ((LPARAM)g_library.GetPack(i) == lParam)
            {
                if (wParam)
                {
                    _TurnPackOn(i, FALSE);
                }
                else
                {
                    g_library.EnablePack(i, FALSE);
                }
                break;
            }
        }
        return 0;

    default:
        break;
    }

    return CSplitView::v_WndProc(hwnd, uMsg, wParam, lParam);
}
