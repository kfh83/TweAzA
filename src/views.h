//---------------------------------------------------------------------------
// The four views of the frame
//---------------------------------------------------------------------------
#ifndef _VIEWS_H
#define _VIEWS_H

#include "splitvw.h"
#include "pane.h"
#include "moreinfo.h"
#include "library.h"
#include "catalog.h"
#include "download.h"
#include "editor.h"
#include "queue.h"
#include "resource.h"

//
// News: what is new in the mods and in Windhawk itself
//
// The frame gets this when the user clicks a link to a mod.  Posted, lParam is the
// id.  Free it with LocalFree.  wParam is TRUE if it is about the changelog.
//
#define FM_SHOWMOD          (WM_APP + 17)

class CNewsPage : public CReadme
{
protected:
    // *** CReadme override ***
    BOOL v_OnLink(LPCWSTR pszUrl);
};

class CNewsView : public CSplitView
{
public:
    enum
    {
        FEED_MODS = 0,
        FEED_APP,
        FEED_MAX
    };

    CNewsView();

    // *** CSplitView overrides ***
    void v_GetStatusText(LPTSTR pszText, int cchText);
    void v_SetFocus();
    HWND v_GetList() { return NULL; }
    BOOL v_IsCommandEnabled(UINT idCmd);
    BOOL v_OnCommand(UINT idCmd);

protected:
    typedef struct tagNEWSFEED
    {
        UINT        idDownload;     // 0 if we are not waiting for one
        BOOL        fFailed;        // the last time
        HDPA        hdpaItems;      // from Feed_Load, NULL until it has worked once
    } NEWSFEED;

    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL v_OnCreate();
    LRESULT v_OnNotify(LPNMHDR) { return 0; }
    BOOL v_OnContextMenu(HWND, POINT) { return FALSE; }

    void _OnDestroy();
    BOOL _IsLoading() const;
    void _Load();
    void _OnFeed(DOWNLOAD *pdl);
    void _UpdatePage();

    CPane       _pane;
    CNewsPage   _page;
    char        *_pszPage;          // what _page shows
    NEWSFEED    _rgFeeds[FEED_MAX];
    BOOL        _fLoaded;           // or at least we have tried
    DWORD       _dwLoaded;          // when that was
};

//
// My Windhawk: installed mods, in folders and modpacks
//
class CModsView : public CSplitView
{
public:
    CModsView();

    // Also call this when the catalog has changed, for the updates
    void OnLibraryChanged();

    // Only means something once the catalog is loaded
    int GetUpdateCount() const;

    // Whether the selected one is, FALSE if there is none
    BOOL IsModHeld();

    // Starts installing the latest version of all mods that have an update
    void UpdateAll();

    // Call this when loading the catalog is over, one way or the other
    void OnCatalogDone();

    // Opens the folder with the mods that have an update
    void ShowUpdates() { SetSearchText(TEXT("")); TreeView_SelectItem(_hwndTree, _htiUpdates); }

    // Only shows the mods that have these words in them, or all of them again if it
    // is empty.  Opening Modpacks or Drafts empties it too, there are no mods in
    // those.  The frame gets FM_UPDATESTATUS then.
    void SetSearchText(LPCTSTR pszText);
    LPCTSTR GetSearchText() const { return _szSearch; }

    // Does nothing if the mod isn't in the current folder.  Leaves the one with the
    // drafts, because that is not where mods are.
    void SelectMod(LPCTSTR pszId);

    // The same as Import in the Mod menu, which asks for a file if this is NULL
    void ImportPacks(LPCTSTR pszPath);

    // Opens the folder with the drafts
    void ShowDraft(LPCTSTR pszPath);

    // Call this when somebody may have saved one
    void RefreshDrafts();

    // *** CSplitView overrides ***
    void v_GetStatusText(LPTSTR pszText, int cchText);
    void v_SetFocus();
    HWND v_GetList();
    BOOL v_IsCommandEnabled(UINT idCmd);
    BOOL v_OnCommand(UINT idCmd);

protected:
    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL v_OnCreate();
    LRESULT v_OnNotify(LPNMHDR pnmh);

    LRESULT _OnTreeNotify(LPNMHDR pnmh);
    LRESULT _OnListNotify(LPNMHDR pnmh);
    LRESULT _OnPackListNotify(LPNMHDR pnmh);
    LRESULT _OnDraftListNotify(LPNMHDR pnmh);
    BOOL v_OnContextMenu(HWND hwndFrom, POINT pt);
    void _FillModMenu(HMENU hmenu);

    BOOL _CreateTree();
    void _UpdateTreeColors();
    HTREEITEM _AddFolder(HTREEITEM htiParent, LPCTSTR pszText, int iFolder, int iIndex);
    HTREEITEM _AddFolderFromString(UINT ids, int iFolder);
    void _SetFolderText(HTREEITEM hti, LPCTSTR pszText);
    void _UpdateCountFolder(HTREEITEM hti, UINT ids, int cMods);
    void _UpdateCounts();
    void _UpdatePackFolders();
    HTREEITEM _GetPackFolder(int iPack);
    LPARAM _GetFolder(HTREEITEM hti);
    BOOL _IsInFolder(const LIBRARYMOD *plm, LPARAM lParamFolder);
    BOOL _IsInList(const LIBRARYMOD *plm, LPARAM lParamFolder);

    int _GetFolderKind();
    BOOL _IsShowingPacks();
    BOOL _IsShowingDrafts();
    const DRAFT *_GetSelectedDraft();
    void _UpdateDraftList();
    void _DeleteSelectedDraft();
    int _GetSelectedPack();
    int _GetPackOfItem(int iItem);
    void _UpdatePackList();
    void _EditPack(int iPack, const MODINFO *pmodFirst);
    void _DeleteSelectedPack();
    BOOL _AskForPackSettings(int iPack);
    BOOL _ConfirmEnableOnly(int iPack);
    void _TurnPackOn(int iPack, BOOL fOnly);
    void _InstallMissing(int iPack);
    void _InstallWithCatalog(int iPack);
    void _ShowPack(int iPack);

    int _GetSelectedMod();
    void _UpdateModList(BOOL fNewFolder);
    void _EnableMod(int iMod, BOOL fEnable);
    void _RemoveSelectedMod();
    void _UpdateList(BOOL fNewFolder);
    void _UpdateInfo();

    CPane       _paneFolders;
    CPane       _paneList;
    CPane       _paneInfo;
    CMoreInfo   _info;
    HWND        _hwndTree;
    HWND        _hwndList;
    HWND        _hwndPackList;      // instead of _hwndList for the Modpacks folder
    HWND        _hwndDraftList;     // ditto for Drafts.  The lParam is a const DRAFT *.
    TCHAR       _szDraft[MAX_PATH]; // path of the draft that is selected
    TCHAR       _szSearch[256];     // from SetSearchText
    HTREEITEM   _htiAll;
    HTREEITEM   _htiEnabled;
    HTREEITEM   _htiDisabled;
    HTREEITEM   _htiUpdates;
    HTREEITEM   _htiLocal;
    HTREEITEM   _htiDrafts;
    HTREEITEM   _htiPacks;
    const MODPACK *_ppackInstall;   // waiting for the catalog, or NULL
    BOOL        _fLoading;          // ignore notifications while updating the controls
};

//
// Left pane of the Search view
//
typedef struct tagSEARCHCRITERIA
{
    TCHAR   szText[256];            // words that all have to be there
    TCHAR   szAuthor[80];           // empty for any author
    BOOL    fHideInstalled;
    UINT    idSort;                 // IDC_SORT*, or 0
} SEARCHCRITERIA;

class CSearchForm : public CImpDlgProc
{
public:
    CSearchForm();
    void SetSearchText(LPCTSTR pszText);
    void GetCriteria(SEARCHCRITERIA *psc);

    // For when the list is sorted in another way
    void ClearSort();

    // Looks for one mod, so nothing else may be in the way of finding it
    void SetModText(LPCTSTR pszText, BOOL fInstalled);

    // Call this once the catalog is there
    void FillAuthors();
    void EnableStop(BOOL fEnable);

protected:
    // *** CImpDlgProc override ***
    INT_PTR v_DlgProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    void _OnInitDialog();
    void _UpdateButtonThemes();

    HFONT       _hfontBold;
};

//
// Search: mods from the catalog
//
// The frame gets this when g_catalog has been loaded, and also when that has
// been started or has failed.
//
#define FM_CATALOGCHANGED   (WM_APP + 6)

class CSearchView : public CSplitView
{
public:
    CSearchView();

    void SetSearchText(LPCTSTR pszText) { _szShow[0] = TEXT('\0'); _form.SetSearchText(pszText); }
    void GetSearchText(LPTSTR pszText, int cchText) const
    {
        GetDlgItemText(_form.GetWindow(), IDC_SEARCHTEXT, pszText, cchText);
    }
    BOOL IsSearchText(HWND hwnd) const { return hwnd == GetDlgItem(_form.GetWindow(), IDC_SEARCHTEXT); }

    // Searches for a mod from the catalog and selects it, now or when the catalog is
    // there
    void ShowMod(LPCTSTR pszId, BOOL fChangelog);

    // Call this when the queue or the library has changed
    void UpdateStates();

    // Gets the latest one, even if we have it already.  Does nothing if it is on
    // the way.
    void LoadCatalog();
    BOOL IsLoadingCatalog() const { return _iCatalog == CAT_LOADING; }

    // FALSE also if there is only an old one, because the last try has failed
    BOOL IsCatalogReady() const { return _iCatalog == CAT_READY; }

    // *** CSplitView overrides ***
    void v_GetStatusText(LPTSTR pszText, int cchText);
    void v_SetFocus();
    HWND v_GetList() { return _hwndList; }
    BOOL v_IsCommandEnabled(UINT idCmd);
    BOOL v_OnCommand(UINT idCmd);

protected:
    enum
    {
        CAT_NONE = 0,               // nobody has asked for it yet
        CAT_LOADING,
        CAT_READY,
        CAT_FAILED,
        CAT_STOPPED
    };

    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL v_OnCreate();
    LRESULT v_OnNotify(LPNMHDR pnmh);

    BOOL v_OnContextMenu(HWND hwndFrom, POINT pt);

    void _OnCatalog(DOWNLOAD *pdl);
    void _ForkSelected();
    void _OnForkSource(DOWNLOAD *pdl);
    void _SetCatalogState(int iCatalog);
    BOOL _IsMatch(const CATALOGMOD *pcm, const SEARCHCRITERIA *psc);
    void _FillList();
    void _AddRow(int iItem, const CATALOGMOD *pcm);
    BOOL _ShowWanted();
    const CATALOGMOD *_GetItem(int iItem);
    int _GetSelection();
    int _CountChecked();
    BOOL _CanAdd(int iItem, BOOL fStart);
    void _AddToQueue(int iItem, BOOL fStart);
    void _UpdateInfo();
    void _UpdateInfoButtons();

    CPane       _paneSearch;
    CPane       _paneList;
    CPane       _paneInfo;
    CSearchForm _form;
    CMoreInfo   _info;
    HWND        _hwndList;          // the lParam is a const CATALOGMOD *
    int         _iCatalog;          // CAT_*
    UINT        _idDownload;        // 0 if we are not waiting for one
    UINT        _idFork;            // ditto, for the source code of _pmodFork
    const MODINFO *_pmodFork;
    TCHAR       _szShow[256];       // from ShowMod, while waiting for the catalog
    BOOL        _fLoading;          // ignore notifications while filling the list
};

// Says why a finished item has failed.  There is a window for everything that the
// compiler has to say.
void ShowQueueDetails(HWND hwnd, const QUEUEITEM *pqi);

//
// Queue: what is waiting to be installed, and what is done
//
class CQueueView : public CSplitView
{
public:
    CQueueView();

    void OnQueueChanged();
    void OnQueueProgress();

    // *** CSplitView overrides ***
    void v_GetStatusText(LPTSTR pszText, int cchText);
    void v_SetFocus();
    HWND v_GetList();
    BOOL v_IsCommandEnabled(UINT idCmd);
    BOOL v_OnCommand(UINT idCmd);

protected:
    BOOL v_OnCreate();
    LRESULT v_OnNotify(LPNMHDR pnmh);
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL v_OnContextMenu(HWND hwndFrom, POINT pt);

    void _AddQueueRow(int iItem);
    void _AddFinishedRow(int iItem);
    int _GetSelection(HWND hwndList);
    int _GetSelectedFinished();
    void _PositionProgress();

    CPane       _paneQueue;
    CPane       _paneFinished;
    HWND        _hwndQueue;
    HWND        _hwndFinished;
    HWND        _hwndProgress;      // child of the queue list, for the first item
    BOOL        _fLoading;          // ignore notifications while filling the lists
};

#endif  // _VIEWS_H
