//---------------------------------------------------------------------------
// Contents of the More Info pane: title, description and a few facts about the
// selected mod, and tabs for everything else
//---------------------------------------------------------------------------
#ifndef _MOREINFO_H
#define _MOREINFO_H

#include "cwndproc.h"
#include "advanced.h"
#include "download.h"
#include "log.h"
#include "readme.h"
#include "settings.h"

class CMoreInfo : public CImpWndProc
{
public:
    CMoreInfo();

    //
    // Installed mods get the Settings, Advanced and Log tabs, mods from the
    // catalog get the Add to Queue and Install Now buttons.
    //
    BOOL Create(HWND hwndParent, BOOL fInstalled);
    void SetMod(const MODINFO *pmod);

    // For things that are not a mod, or empty strings if there is nothing to
    // show.  This hides the tabs, so the description can have more than one line.
    void SetText(LPCTSTR pszTitle, LPCTSTR pszDescription);
    void EnableInstall(BOOL fQueue, BOOL fInstall);

    // Goes to the Changelog tab, also for the next mod if this one has none
    void ShowChangelog();

protected:
    // From left to right.  Changelog and Log are not always there.
    enum
    {
        TAB_DETAILS = 0,
        TAB_SETTINGS,
        TAB_SOURCE,
        TAB_CHANGELOG,
        TAB_ADVANCED,
        TAB_LOG,
        TAB_MAX
    };

    enum
    {
        FACT_AUTHOR = 0,
        FACT_VERSION,
        FACT_ARCHITECTURE,
        FACT_IDENTIFIER,
        FACT_PROCESSES,                     // can be long, so it gets the rest
        FACT_MAX
    };

    // Where we are with the source code of the mod, and with its changelog
    enum
    {
        SRC_NONE = 0,                       // the mod is not on the web site
        SRC_WANTED,                         // as soon as somebody wants to see it
        SRC_LOADING,
        SRC_READY,                          // in g_sources, or in _pchChangelog
        SRC_FAILED
    };

    // *** CImpWndProc override ***
    LRESULT v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL _OnCreate();
    void _OnPaint();
    void _AddPage(int iTab, HWND hwndPage);
    int _FindTab(int iTab);
    void _ShowTab(int iTab, BOOL fShow);
    void _SelectTab();
    HWND _CreateTextPage();
    void _SetHeader(LPCTSTR pszTitle, LPCTSTR pszDescription);
    LPCTSTR _GetFact(int iFact, LPTSTR pszLabel, int cchLabel);
    BOOL _GetFactRects(HDC hdc, RECT *prgrcLabel, RECT *prgrcValue);
    void _UpdateTip();
    HWND _CreateButton(UINT ids, UINT idCmd);
    void _EnableButton(HWND hwndButton, BOOL fEnable);
    void _Layout();
    int _GetCurrentTab();
    void _SizePage();
    void _ShowCurrentTab();
    void _UpdateLog();
    const struct tagMODSOURCE *_GetSource();
    void _InitSource();
    void _WaitForFiles();
    void _LoadSource();
    void _OnSource(DOWNLOAD *pdl);
    void _ShowSource();
    void _InitChangelog();
    void _LoadChangelog();
    void _OnChangelog(DOWNLOAD *pdl);
    void _ShowChangelog();
    void _UpdateFont();

    HWND            _hwndTabs;
    HWND            _hwndQueue;             // these two are NULL for installed mods
    HWND            _hwndInstall;
    HWND            _hwndTip;               // all of the processes, if they don't fit
    HWND            _rghwndPage[TAB_MAX];   // NULL if there is never such a tab
    int             _iTab;                  // TAB_*, the one that the user has picked.  This
                                            // mod may not have it.
    CReadme         _readme;                // the Details tab
    CReadme         _changelog;
    CSettingsPage   _settings;
    CAdvancedPage   _advanced;
    CLogPage        _log;
    HFONT           _hfontBold;
    const MODINFO   *_pmod;                 // NULL after SetText
    int             _iSource;               // SRC_*
    UINT            _idDownload;            // 0 if we are not waiting for one
    int             _iChangelog;            // SRC_*
    UINT            _idChangelog;           // same as _idDownload
    char            *_pchChangelog;         // what _changelog shows
    UINT            _cchChangelog;
    TCHAR           _szTitle[80];
    TCHAR           _szDescription[2048];
    BOOL            _fInstalled;
};

#endif  // _MOREINFO_H
