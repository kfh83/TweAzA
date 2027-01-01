#include "precomp.h"
#include "views.h"
#include "catalog.h"
#include "columns.h"
#include "library.h"
#include "modsrc.h"
#include "queue.h"
#include "resource.h"
#include "skinart.h"
#include "util.h"
#include "versdlg.h"

#define SVM_CATALOG         (WM_APP + 2)    // from Download_Start
#define SVM_FORKSOURCE      (WM_APP + 3)    // ditto

// Indexes into c_rgcdResults
#define ICOL_USERS          2
#define ICOL_RATING         3
#define ICOL_UPDATED        4
#define ICOL_STATUS         5

static const COLUMNDEF c_rgcdResults[] =
{
    { IDS_COL_TITLE,        230,    LVCFMT_LEFT },
    { IDS_COL_AUTHOR,       90,     LVCFMT_LEFT },
    { IDS_COL_USERS,        65,     LVCFMT_RIGHT,   FALSE,  TRUE },
    { IDS_COL_RATING,       92,     LVCFMT_LEFT,    FALSE,  TRUE },     // five stars
    { IDS_COL_UPDATED,      80,     LVCFMT_LEFT,    FALSE,  TRUE },
    { IDS_COL_STATUS,       80,     LVCFMT_LEFT },
    { IDS_COL_VERSION,      60,     LVCFMT_LEFT,    TRUE },
    { IDS_COL_PROCESSES,    200,    LVCFMT_LEFT,    TRUE },
};

//****************************************************************************
//
//  CSearchForm
//

CSearchForm::CSearchForm() : _hfontBold(NULL)
{
}

void CSearchForm::SetSearchText(LPCTSTR pszText)
{
    HWND hwndEdit = GetDlgItem(_hwnd, IDC_SEARCHTEXT);
    SetWindowText(hwndEdit, pszText);
    Edit_SetSel(hwndEdit, 0, -1);
}

void CSearchForm::SetModText(LPCTSTR pszText, BOOL fInstalled)
{
    SetSearchText(pszText);
    ComboBox_SetCurSel(GetDlgItem(_hwnd, IDC_SEARCHAUTHOR), 0);
    if (fInstalled)
    {
        CheckDlgButton(_hwnd, IDC_HIDEINSTALLED, BST_UNCHECKED);
    }
}

void CSearchForm::GetCriteria(SEARCHCRITERIA *psc)
{
    GetDlgItemText(_hwnd, IDC_SEARCHTEXT, psc->szText, ARRAYSIZE(psc->szText));

    // The first one is for any author
    HWND hwndAuthor = GetDlgItem(_hwnd, IDC_SEARCHAUTHOR);
    psc->szAuthor[0] = TEXT('\0');
    if (ComboBox_GetCurSel(hwndAuthor) > 0)
    {
        GetWindowText(hwndAuthor, psc->szAuthor, ARRAYSIZE(psc->szAuthor));
    }

    psc->fHideInstalled = IsDlgButtonChecked(_hwnd, IDC_HIDEINSTALLED);

    psc->idSort = 0;
    for (int i = IDC_SORTPOPULARTOP; i <= IDC_SORTUPDATED; i++)
    {
        if (IsDlgButtonChecked(_hwnd, i))
        {
            psc->idSort = i;
        }
    }
}

void CSearchForm::ClearSort()
{
    for (int i = IDC_SORTPOPULARTOP; i <= IDC_SORTUPDATED; i++)
    {
        CheckDlgButton(_hwnd, i, BST_UNCHECKED);
    }
}

void CSearchForm::FillAuthors()
{
    HWND hwndAuthor = GetDlgItem(_hwnd, IDC_SEARCHAUTHOR);

    // n.b. some of them may be there already, from the last time
    TCHAR szSelected[80];
    GetWindowText(hwndAuthor, szSelected, ARRAYSIZE(szSelected));

    SetWindowRedraw(hwndAuthor, FALSE);
    for (int i = 0; i < g_catalog.GetCount(); i++)
    {
        LPCTSTR pszAuthor = g_catalog.GetMod(i)->mod.pszAuthor;
        if (pszAuthor[0] && ComboBox_FindStringExact(hwndAuthor, 0, pszAuthor) == CB_ERR)
        {
            ComboBox_AddString(hwndAuthor, pszAuthor);
        }
    }

    // The list is sorted, but this one always has to be the first
    TCHAR szText[80];
    LoadString(g_hinst, IDS_ANYAUTHOR, szText, ARRAYSIZE(szText));
    int iItem = ComboBox_FindStringExact(hwndAuthor, -1, szText);
    if (iItem > 0)
    {
        ComboBox_DeleteString(hwndAuthor, iItem);
        ComboBox_InsertString(hwndAuthor, 0, szText);
    }
    iItem = szSelected[0] ? ComboBox_FindStringExact(hwndAuthor, -1, szSelected) : 0;
    ComboBox_SetCurSel(hwndAuthor, max(iItem, 0));
    SetWindowRedraw(hwndAuthor, TRUE);
}

void CSearchForm::EnableStop(BOOL fEnable)
{
    HWND hwndStop = GetDlgItem(_hwnd, IDM_SEARCH_STOP);

    // A disabled window can't have the focus, and won't give it back either
    if (!fEnable && GetFocus() == hwndStop)
    {
        SetFocus(GetDlgItem(_hwnd, IDC_SEARCHTEXT));
    }
    EnableWindow(hwndStop, fEnable);
}

void CSearchForm::_OnInitDialog()
{
    LOGFONT lf;
    if (GetObject(GetWindowFont(_hwnd), sizeof(lf), &lf))
    {
        lf.lfWeight = FW_BOLD;
        _hfontBold = CreateFontIndirect(&lf);
        SetWindowFont(GetDlgItem(_hwnd, IDC_SEARCHHEADING), _hfontBold, FALSE);
    }

    // FillAuthors adds the rest
    HWND hwndAuthor = GetDlgItem(_hwnd, IDC_SEARCHAUTHOR);
    TCHAR szText[80];
    LoadString(g_hinst, IDS_ANYAUTHOR, szText, ARRAYSIZE(szText));
    ComboBox_AddString(hwndAuthor, szText);
    ComboBox_SetCurSel(hwndAuthor, 0);
    Edit_LimitText(GetDlgItem(_hwnd, IDC_SEARCHTEXT), ARRAYSIZE(((SEARCHCRITERIA *)NULL)->szText) - 1);

    CheckRadioButton(_hwnd, IDC_SORTPOPULARTOP, IDC_SORTUPDATED, IDC_SORTPOPULARTOP);
    _UpdateButtonThemes();
}

// The visual style would draw the text of these with its own color, which may be the
// same as our background
void CSearchForm::_UpdateButtonThemes()
{
    LPCWSTR pwzTheme = g_skin.IsColorSet(SKC_LISTTEXT) ? L"" : NULL;
    for (int i = IDC_SORTPOPULARTOP; i <= IDC_SORTUPDATED; i++)
    {
        SetWindowTheme(GetDlgItem(_hwnd, i), pwzTheme, pwzTheme);
    }
    SetWindowTheme(GetDlgItem(_hwnd, IDC_HIDEINSTALLED), pwzTheme, pwzTheme);
}

INT_PTR CSearchForm::v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_INITDIALOG:
        _OnInitDialog();
        return FALSE;       // don't take the focus

    case WM_DESTROY:
        if (_hfontBold)
        {
            DeleteFont(_hfontBold);
            _hfontBold = NULL;
        }
        return TRUE;

    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        // Same background as the folder tree, not a dialog
        SetTextColor((HDC)wParam, g_skin.GetColor(SKC_LISTTEXT));
        SetBkColor((HDC)wParam, g_skin.GetColor(SKC_LIST));
        return (INT_PTR)g_skin.GetBrush(SKC_LIST);

    case WM_SYSCOLORCHANGE:
        _UpdateButtonThemes();
        InvalidateRect(hwnd, NULL, TRUE);
        return TRUE;

    case WM_DRAWITEM:
        {
            LPDRAWITEMSTRUCT pdis = (LPDRAWITEMSTRUCT)lParam;
            FillRect(pdis->hDC, &pdis->rcItem, g_skin.GetBrush(SKC_LIST));
            ImageList_Draw(g_himlInfo, II_SEARCH, pdis->hDC, 0, 0, ILD_TRANSPARENT);
        }
        return TRUE;

    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDM_SEARCH_NOW:
        case IDM_SEARCH_STOP:
            SendCommand(hwnd, LOWORD(wParam));
            break;

        case IDC_SORTPOPULARTOP:
        case IDC_SORTTRENDING:
        case IDC_SORTPOPULAR:
        case IDC_SORTTOPRATED:
        case IDC_SORTNEWEST:
        case IDC_SORTUPDATED:
        case IDC_HIDEINSTALLED:
        case IDC_SEARCHAUTHOR:
            // These don't wait for Search Now
            if (HIWORD(wParam) == ((LOWORD(wParam) == IDC_SEARCHAUTHOR) ? CBN_SELCHANGE : BN_CLICKED))
            {
                SendCommand(hwnd, IDM_SEARCH_NOW);
            }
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
//  CSearchView
//

CSearchView::CSearchView() : CSplitView(TEXT("Search"), 240, 270), _hwndList(NULL), _iCatalog(CAT_NONE),
                             _idDownload(0), _idFork(0), _pmodFork(NULL), _fLoading(FALSE)
{
    _szShow[0] = TEXT('\0');
}

// For the headers, the text of these is made for people
static BOOL _CompareResults(LPARAM lParam1, LPARAM lParam2, int iColumn, int *piResult)
{
    const CATALOGMOD *pcm1 = (const CATALOGMOD *)lParam1;
    const CATALOGMOD *pcm2 = (const CATALOGMOD *)lParam2;
    switch (iColumn)
    {
    case ICOL_USERS:
        *piResult = pcm1->cUsers - pcm2->cUsers;
        return TRUE;

    case ICOL_RATING:
        *piResult = pcm1->iRating - pcm2->iRating;
        return TRUE;

    case ICOL_UPDATED:
        *piResult = (pcm1->dUpdated > pcm2->dUpdated) - (pcm1->dUpdated < pcm2->dUpdated);
        return TRUE;

    default:
        return FALSE;
    }
}

BOOL CSearchView::v_OnCreate()
{
    if (!_paneSearch.Create(_hwnd, IDS_SEARCH, IDM_VIEW_LEFTPANE) ||
        !_form.Create(_paneSearch.GetWindow(), IDD_SEARCHFORM))
    {
        return FALSE;
    }

    // The form can't scroll, so the ad has to leave enough room for all of it.  n.b.
    // it only has the size from the template until SetChild.
    RECT rcForm;
    GetClientRect(_form.GetWindow(), &rcForm);
    if (!_CreateAd(_paneSearch.GetHeightFor(rcForm.bottom)))
    {
        return FALSE;
    }
    _paneSearch.SetChild(_form.GetWindow());
    ShowWindow(_form.GetWindow(), SW_SHOW);

    if (!_paneList.Create(_hwnd, 0, 0))
    {
        return FALSE;
    }
    _hwndList = CreateReportView(_paneList.GetWindow(), IDC_LIST, LVS_EX_CHECKBOXES,
                                 c_rgcdResults, ARRAYSIZE(c_rgcdResults), SZ_OPTSEARCHCOLUMNS);
    if (!_hwndList)
    {
        return FALSE;
    }
    _paneList.SetChild(_hwndList);
    ListView_SetImageList(_hwndList, g_himlSmall, LVSIL_SMALL);
    ListColumns_EnableSort(_hwndList, _CompareResults);

    if (!_paneInfo.Create(_hwnd, IDS_MOREINFO, IDM_VIEW_MOREINFO) ||
        !_info.Create(_paneInfo.GetWindow(), FALSE))
    {
        return FALSE;
    }
    _paneInfo.SetChild(_info.GetWindow());

    _rghwndPane[SP_LEFT]   = _paneSearch.GetWindow();
    _rghwndPane[SP_TOP]    = _paneList.GetWindow();
    _rghwndPane[SP_BOTTOM] = _paneInfo.GetWindow();

    _UpdateInfo();
    return TRUE;
}

//****************************************************************************
//
//  Catalog
//

void CSearchView::LoadCatalog()
{
    if (_iCatalog != CAT_LOADING)
    {
        _idDownload = Download_Start(_hwnd, SVM_CATALOG, SZ_MODSHOST, SZ_CATALOGPATH);
        _SetCatalogState(_idDownload ? CAT_LOADING : CAT_FAILED);
    }
}

void CSearchView::_OnCatalog(DOWNLOAD *pdl)
{
    // The user may have stopped it, and even started it again
    if (pdl->id == _idDownload)
    {
        _idDownload = 0;
        if (pdl->pch && g_catalog.Load(pdl->pch, pdl->cch))
        {
            _SetCatalogState(CAT_READY);
            _form.FillAuthors();
            if (!_szShow[0] || !_ShowWanted())
            {
                _szShow[0] = TEXT('\0');
                _FillList();
            }
        }
        else
        {
            _SetCatalogState(CAT_FAILED);
        }
    }
    Download_Free(pdl);
}

// This is always the latest version, even if an older one is installed
void CSearchView::_ForkSelected()
{
    const MODINFO *pmod = &_GetItem(_GetSelection())->mod;
    const MODSOURCE *pms = g_sources.Find(pmod->pszId);
    WCHAR wzPath[256];
    if (pms)
    {
        Editor_ForkMod(_hwnd, pmod->pszId, pms);
        return;
    }

    // Come back later.  n.b. the catalog never throws a mod away.
    _pmodFork = pmod;
    _idFork = ModSource_GetPath(pmod->pszId, wzPath, ARRAYSIZE(wzPath)) ?
              Download_Start(_hwnd, SVM_FORKSOURCE, SZ_MODSHOST, wzPath) : 0;
    if (!_idFork)
    {
        ShowMessage(_hwnd, IDS_FORKFAILED, pmod->pszTitle);
    }
    SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
}

void CSearchView::_OnForkSource(DOWNLOAD *pdl)
{
    if (pdl->id == _idFork)
    {
        BOOL fOK = pdl->pch && g_sources.Add(_pmodFork->pszId, &pdl->pch, pdl->cch);
        _idFork = 0;
        SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
        if (fOK)
        {
            Editor_ForkMod(_hwnd, _pmodFork->pszId, g_sources.Find(_pmodFork->pszId));
        }
        else
        {
            ShowMessage(_hwnd, IDS_FORKFAILED, _pmodFork->pszTitle);
        }
    }
    Download_Free(pdl);
}

void CSearchView::_SetCatalogState(int iCatalog)
{
    _iCatalog = iCatalog;
    _form.EnableStop(iCatalog == CAT_LOADING);
    if (iCatalog == CAT_FAILED || iCatalog == CAT_STOPPED)
    {
        _szShow[0] = TEXT('\0');
    }

    // There is another text for the empty list now
    ListView_DeleteAllItems(_hwndList);
    SendMessage(_hwndList, LVM_RESETEMPTYTEXT, 0, 0);
    InvalidateRect(_hwndList, NULL, TRUE);
    SendMessage(GetParent(_hwnd), FM_CATALOGCHANGED, 0, 0);
}

//****************************************************************************
//
//  Results
//

BOOL CSearchView::_IsMatch(const CATALOGMOD *pcm, const SEARCHCRITERIA *psc)
{
    const MODINFO *pmod = &pcm->mod;
    return (!psc->szAuthor[0] || StrCmpI(psc->szAuthor, pmod->pszAuthor) == 0) &&
           !(psc->fHideInstalled && g_library.FindMod(pmod) >= 0) &&
           ModInfo_HasWords(pmod, psc->szText);
}

// Highest first for all of them.  lParam is one of the IDC_SORT* values.
static int CALLBACK _CompareMods(void *pv1, void *pv2, LPARAM lParam)
{
    const CATALOGMOD *pcm1 = (const CATALOGMOD *)pv1;
    const CATALOGMOD *pcm2 = (const CATALOGMOD *)pv2;
    double d = 0;
    switch (lParam)
    {
    case IDC_SORTPOPULARTOP:    d = pcm2->dPopularity - pcm1->dPopularity;              break;
    case IDC_SORTTRENDING:      d = pcm2->dTrend - pcm1->dTrend;                        break;
    case IDC_SORTPOPULAR:       d = (double)pcm2->cUsers - pcm1->cUsers;                break;
    case IDC_SORTTOPRATED:      d = (double)pcm2->iRating - pcm1->iRating;              break;
    case IDC_SORTNEWEST:        d = pcm2->dPublished - pcm1->dPublished;                break;
    case IDC_SORTUPDATED:       d = pcm2->dUpdated - pcm1->dUpdated;                    break;
    }

    if (d != 0)
    {
        return (d > 0) ? 1 : -1;
    }
    return StrCmpI(pcm1->mod.pszTitle, pcm2->mod.pszTitle);
}

void CSearchView::_AddRow(int iItem, const CATALOGMOD *pcm)
{
    // This is for screen readers, what gets drawn are the stars
    TCHAR szRating[8];
    wnsprintf(szRating, ARRAYSIZE(szRating), TEXT("%d.%d"),
              pcm->iRating / 2, (pcm->iRating & 1) ? 5 : 0);

    TCHAR szUsers[32];
    TCHAR szUpdated[80];
    FormatCount(pcm->cUsers, szUsers, ARRAYSIZE(szUsers));
    FormatDate(pcm->dUpdated, szUpdated, ARRAYSIZE(szUpdated));

    const LPCTSTR rgpsz[] =
    {
        pcm->mod.pszTitle, pcm->mod.pszAuthor, szUsers, szRating, szUpdated,
        TEXT(""),       // UpdateStates fills in the status
        pcm->mod.pszVersion, pcm->mod.pszProcesses
    };
    ListView_AddRow(_hwndList, iItem, II_MOD, (LPARAM)pcm, rgpsz, ARRAYSIZE(rgpsz));
}

//***   CSearchView::_FillList
// NOTES
//  Mods that are checked stay that way, as long as they are still in the list.
void CSearchView::_FillList()
{
    HDPA hdpaResults = DPA_Create(256);
    HDPA hdpaChecked = DPA_Create(16);
    if (hdpaResults && hdpaChecked)
    {
        SEARCHCRITERIA sc;
        _form.GetCriteria(&sc);
        for (int i = 0; i < g_catalog.GetCount(); i++)
        {
            const CATALOGMOD *pcm = g_catalog.GetMod(i);
            if (_IsMatch(pcm, &sc))
            {
                DPA_AppendPtr(hdpaResults, (void *)pcm);
            }
        }

        // The form and the headers can't both be right.  The last one that the user has
        // clicked is, see LCN_SORTED for the other way around.
        if (sc.idSort)
        {
            DPA_Sort(hdpaResults, _CompareMods, sc.idSort);
            ListColumns_SetSortColumn(_hwndList, -1);
        }

        for (int i = 0; i < ListView_GetItemCount(_hwndList); i++)
        {
            if (ListView_IsChecked(_hwndList, i))
            {
                DPA_AppendPtr(hdpaChecked, (void *)_GetItem(i));
            }
        }

        LISTSELECTION ls;
        _fLoading = TRUE;
        ListView_BeginFill(_hwndList, &ls);
        int cResults = DPA_GetPtrCount(hdpaResults);
        ListView_SetItemCount(_hwndList, cResults);
        for (int i = 0; i < cResults; i++)
        {
            _AddRow(i, (const CATALOGMOD *)DPA_GetPtr(hdpaResults, i));
        }

        // Start at the top, unless the selected one is still in there
        ls.iItem = 0;
        UpdateStates();
        for (int i = 0; i < cResults && DPA_GetPtrCount(hdpaChecked) > 0; i++)
        {
            if (DPA_GetPtrIndex(hdpaChecked, _GetItem(i)) >= 0)
            {
                ListView_SetCheckState(_hwndList, i, TRUE);
            }
        }
        ListColumns_Sort(_hwndList);
        ListView_EndFill(_hwndList, &ls);
        _fLoading = FALSE;

        _UpdateInfo();
        SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
    }

    // DPA_Destroy ignores NULL
    DPA_Destroy(hdpaResults);
    DPA_Destroy(hdpaChecked);
}

void CSearchView::ShowMod(LPCTSTR pszId, BOOL fChangelog)
{
    if (fChangelog)
    {
        // The user may have closed it
        ShowPane(SP_BOTTOM, TRUE);
        _info.ShowChangelog();
        SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
    }

    StrCpyN(_szShow, pszId, ARRAYSIZE(_szShow));
    if (_iCatalog != CAT_READY || !_ShowWanted())
    {
        // It may be newer than our catalog.  If there is no other one, this leaves
        // something in the form that Search Now can find the mod with.
        MODINFO mod = { 0 };
        mod.pszId = pszId;
        _form.SetModText(pszId, g_library.FindMod(&mod) >= 0);
        LoadCatalog();
    }
    SetFocus(_hwndList);
}

// returns:
//      FALSE if the mod in _szShow isn't in the catalog, nothing has changed then
BOOL CSearchView::_ShowWanted()
{
    const MODINFO *pmod = g_catalog.Find(_szShow);
    if (!pmod)
    {
        return FALSE;
    }
    _szShow[0] = TEXT('\0');
    _form.SetModText(pmod->pszTitle, g_library.FindMod(pmod) >= 0);
    _FillList();

    // There can be others that have the same words in them
    int iItem = ListView_FindParam(_hwndList, (LPARAM)CONTAINING_RECORD(pmod, CATALOGMOD, mod));
    if (iItem >= 0)
    {
        ListView_SetItemState(_hwndList, iItem, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(_hwndList, iItem, FALSE);
    }
    return TRUE;
}

void CSearchView::v_GetStatusText(LPTSTR pszText, int cchText)
{
    if (_iCatalog != CAT_READY)
    {
        LoadString(g_hinst, (_iCatalog == CAT_LOADING) ? IDS_LOADING : IDS_STATUS_NOCATALOG,
                   pszText, cchText);
        return;
    }

    int cChecked = _CountChecked();

    // n.b. the first string doesn't use the second number
    TCHAR szFormat[80];
    LoadString(g_hinst, (cChecked == 0) ? IDS_STATUS_FOUND : IDS_STATUS_FOUNDCHECKED,
               szFormat, ARRAYSIZE(szFormat));
    wnsprintf(pszText, cchText, szFormat, ListView_GetItemCount(_hwndList), cChecked);
}

void CSearchView::v_SetFocus()
{
    SetFocus(IsPaneVisible(SP_LEFT) ? GetDlgItem(_form.GetWindow(), IDC_SEARCHTEXT) : _hwndList);
}

const CATALOGMOD *CSearchView::_GetItem(int iItem)
{
    return (const CATALOGMOD *)ListView_GetParam(_hwndList, iItem);
}

// returns:
//      index of the selected result, or -1 if there is none
int CSearchView::_GetSelection()
{
    return ListView_GetNextItem(_hwndList, -1, LVNI_SELECTED);
}

int CSearchView::_CountChecked()
{
    int cChecked = 0;
    for (int i = ListView_GetItemCount(_hwndList) - 1; i >= 0; i--)
    {
        if (ListView_IsChecked(_hwndList, i))
        {
            cChecked++;
        }
    }
    return cChecked;
}

// Whether the latest version of the mod is installed, or the user wants to keep the
// one that is
static BOOL _IsInstalled(const MODINFO *pmod)
{
    int iMod = g_library.FindMod(pmod);
    return iMod >= 0 && !g_library.HasUpdate(iMod);
}

// Something that is in the queue already can't be added again, but it can still
// be started right away.
BOOL CSearchView::_CanAdd(int iItem, BOOL fStart)
{
    if (iItem < 0 || _IsInstalled(&_GetItem(iItem)->mod))
    {
        return FALSE;
    }

    int iQueue = g_queue.Find(&_GetItem(iItem)->mod);
    return iQueue < 0 || (fStart && iQueue >= g_queue.GetStartedCount());
}

void CSearchView::_AddToQueue(int iItem, BOOL fStart)
{
    if (_CanAdd(iItem, fStart))
    {
        g_queue.Add(&_GetItem(iItem)->mod, fStart);
    }
}

void CSearchView::_UpdateInfo()
{
    int iItem = _GetSelection();
    if (iItem >= 0)
    {
        _info.SetMod(&_GetItem(iItem)->mod);
    }
    else
    {
        _info.SetText(TEXT(""), TEXT(""));
    }
    _UpdateInfoButtons();
}

void CSearchView::_UpdateInfoButtons()
{
    int iItem = _GetSelection();
    _info.EnableInstall(_CanAdd(iItem, FALSE), _CanAdd(iItem, TRUE));
}

// The status column says which results are installed, and which are about to be.
// Only the rest of them have a check box.
void CSearchView::UpdateStates()
{
    for (int i = ListView_GetItemCount(_hwndList) - 1; i >= 0; i--)
    {
        TCHAR szState[40];
        szState[0] = TEXT('\0');

        const MODINFO *pmod = &_GetItem(i)->mod;
        int iQueue = g_queue.Find(pmod);
        if (iQueue >= 0)
        {
            LoadString(g_hinst, g_queue.GetStateString(iQueue), szState, ARRAYSIZE(szState));
        }
        else if (g_library.FindMod(pmod) >= 0)
        {
            const LIBRARYMOD *plm = g_library.GetMod(g_library.FindMod(pmod));
            UINT ids = !_IsInstalled(pmod) ? IDS_STATE_UPDATE :
                       plm->pmod->pszBlocked ? IDS_STATE_BLOCKED :
                       plm->fHeld ? IDS_STATE_HELD : IDS_STATE_INSTALLED;
            LoadString(g_hinst, ids, szState, ARRAYSIZE(szState));
        }
        ListView_SetItemText(_hwndList, i, ICOL_STATUS, szState);
        ListView_ShowCheckBox(_hwndList, i, _CanAdd(i, FALSE));
    }

    _UpdateInfoButtons();
}

BOOL CSearchView::v_IsCommandEnabled(UINT idCmd)
{
    switch (idCmd)
    {
    case IDM_MOD_QUEUE:
    case IDM_MOD_INSTALL:
        return _CountChecked() > 0 || _CanAdd(_GetSelection(), idCmd == IDM_MOD_INSTALL);

    case IDM_INFO_QUEUE:
    case IDM_INFO_INSTALL:
        return _CanAdd(_GetSelection(), idCmd == IDM_INFO_INSTALL);

    case IDM_MOD_FORK:
        return _GetSelection() >= 0 && !_idFork;

    case IDM_MOD_VERSIONS:
        return _GetSelection() >= 0 && Versions_CanShow(&_GetItem(_GetSelection())->mod);

    default:
        return FALSE;
    }
}

BOOL CSearchView::v_OnContextMenu(HWND hwndFrom, POINT pt)
{
    if (hwndFrom != _hwndList)
    {
        return FALSE;
    }

    //
    // A checked result stands for all of the checked ones.  Any other result is
    // only about itself, no matter what else is checked.
    //
    UINT idMenu = IDR_SEARCHMENU;
    int iItem = ListView_GetContextItem(_hwndList, &pt);
    if (iItem >= 0)
    {
        idMenu = ListView_IsChecked(_hwndList, iItem) ? IDR_CHECKEDMENU : IDR_RESULTMENU;
    }

    ShowContextMenu(_hwnd, LoadMenu(g_hinst, MAKEINTRESOURCE(idMenu)), pt);
    return TRUE;
}

BOOL CSearchView::v_OnCommand(UINT idCmd)
{
    switch (idCmd)
    {
    case IDM_MOD_QUEUE:
    case IDM_MOD_INSTALL:
        {
            // The checked ones, or the selected one if nothing is checked
            BOOL fStart = (idCmd == IDM_MOD_INSTALL);
            if (_CountChecked() == 0)
            {
                _AddToQueue(_GetSelection(), fStart);
            }
            else
            {
                // n.b. adding a result takes its check box away
                for (int i = 0; i < ListView_GetItemCount(_hwndList); i++)
                {
                    if (ListView_IsChecked(_hwndList, i))
                    {
                        _AddToQueue(i, fStart);
                    }
                }
            }
        }
        return TRUE;

    case IDM_INFO_QUEUE:
    case IDM_INFO_INSTALL:
        _AddToQueue(_GetSelection(), idCmd == IDM_INFO_INSTALL);
        return TRUE;

    case IDM_MOD_FORK:
        _ForkSelected();
        return TRUE;

    case IDM_MOD_VERSIONS:
        Versions_Show(_hwnd, &_GetItem(_GetSelection())->mod);
        return TRUE;

    case IDM_SEARCH_NOW:
        _szShow[0] = TEXT('\0');
        if (_iCatalog == CAT_READY)
        {
            _FillList();
        }
        else
        {
            LoadCatalog();
        }
        return TRUE;

    case IDM_SEARCH_STOP:
        if (_iCatalog == CAT_LOADING)
        {
            _idDownload = 0;
            _SetCatalogState(CAT_STOPPED);
        }
        return TRUE;

    default:
        return FALSE;
    }
}

LRESULT CSearchView::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_WINDOWPOSCHANGED:
        // Not before somebody wants to see it.  n.b. the frame shows us with
        // SetWindowPos, there is no WM_SHOWWINDOW for that.
        if ((((const WINDOWPOS *)lParam)->flags & SWP_SHOWWINDOW) && _iCatalog == CAT_NONE)
        {
            LoadCatalog();
        }
        break;

    case SVM_CATALOG:
        _OnCatalog((DOWNLOAD *)lParam);
        return 0;

    case SVM_FORKSOURCE:
        _OnForkSource((DOWNLOAD *)lParam);
        return 0;

    default:
        break;
    }

    return CSplitView::v_WndProc(hwnd, uMsg, wParam, lParam);
}

LRESULT CSearchView::v_OnNotify(LPNMHDR pnmh)
{
    if (pnmh->hwndFrom != _hwndList)
    {
        return 0;
    }

    LPNMLISTVIEW pnmlv = (LPNMLISTVIEW)pnmh;
    switch (pnmh->code)
    {
    case LCN_SORTED:
        _form.ClearSort();
        break;

    case LVN_ITEMCHANGING:
        // The space bar would give results a check box that shouldn't have one
        return (pnmlv->uNewState & LVIS_STATEIMAGEMASK) && !_CanAdd(pnmlv->iItem, FALSE);

    case NM_CUSTOMDRAW:
        {
            LPNMLVCUSTOMDRAW plvcd = (LPNMLVCUSTOMDRAW)pnmh;
            if (plvcd->nmcd.dwDrawStage & CDDS_SUBITEM)
            {
                if (plvcd->iSubItem != ICOL_RATING)
                {
                    return CDRF_DODEFAULT;
                }
                ListView_DrawRating(plvcd, _GetItem((int)plvcd->nmcd.dwItemSpec)->iRating);
                return CDRF_SKIPDEFAULT;
            }

            LRESULT lres = ListView_DrawBackground(plvcd);
            if (plvcd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
            {
                lres |= CDRF_NOTIFYSUBITEMDRAW;
            }
            return lres;
        }

    case LVN_GETEMPTYMARKUP:
        {
            static const struct
            {
                int     iCatalog;
                UINT    ids;
            } c_rgText[] =
            {
                { CAT_LOADING,  IDS_CATALOGLOADING },
                { CAT_READY,    IDS_NORESULTS },
                { CAT_FAILED,   IDS_CATALOGFAILED },
                { CAT_STOPPED,  IDS_CATALOGSTOPPED },
            };

            NMLVEMPTYMARKUP *pnmem = (NMLVEMPTYMARKUP *)pnmh;
            for (int i = 0; i < ARRAYSIZE(c_rgText); i++)
            {
                if (c_rgText[i].iCatalog == _iCatalog)
                {
                    pnmem->dwFlags = EMF_CENTERED;
                    LoadStringW(g_hinst, c_rgText[i].ids, pnmem->szMarkup, ARRAYSIZE(pnmem->szMarkup));
                    return TRUE;
                }
            }
        }
        break;

    case LVN_ITEMCHANGED:
        if (!_fLoading)
        {
            UINT uChanged = pnmlv->uNewState ^ pnmlv->uOldState;

            if (uChanged & LVIS_SELECTED)
            {
                if (pnmlv->uNewState & LVIS_SELECTED)
                {
                    _UpdateInfo();
                }
                _UpdateInfoButtons();
            }
            if (uChanged & (LVIS_SELECTED | LVIS_STATEIMAGEMASK))
            {
                SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
            }
        }
        break;

    default:
        break;
    }

    return 0;
}
