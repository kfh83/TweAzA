#include "precomp.h"
#include "moreinfo.h"
#include "catalog.h"
#include "html.h"
#include "library.h"
#include "modsrc.h"
#include "resource.h"
#include "reviews.h"
#include "skinart.h"
#include "skindlg.h"
#include "util.h"

#define CXY_MARGIN          7       // all of these are at 96 DPI
#define CY_HEADER           32      // title and description
#define CY_FACTS            19      // the line below them, with the space above it
#define CX_FACTGAP          16
#define CX_LABELGAP         4
#define CX_TIP              400
#define CX_BUTTON           90
#define CY_BUTTON           23
#define CX_BUTTONGAP        6
#define CXY_PAGEMARGIN      3       // around a page, in addition to what the tabs leave free

// Next to the list there is not much room for a line, but for a lot of them
#define CX_TALLMAX          480
#define CY_TALLMIN          380
#define CY_LINEGAP          3
#define CDESCRIPTIONLINES   4

// Don't download anything for the mods that somebody only passes on the way to
// another one
#define IDT_SOURCE          1
#define SOURCE_DELAY        250     // ms

#define MIM_SOURCE          (WM_APP + 1)    // from Download_Start
#define MIM_WEBFILE         (WM_APP + 2)    // ditto

const TCHAR c_szMoreInfoClass[] = TEXT("TweAzAMoreInfo");

CMoreInfo::CMoreInfo() : _hwndTabs(NULL), _hwndQueue(NULL), _hwndInstall(NULL),
                         _hwndTip(NULL), _iTab(TAB_DETAILS), _hfontBold(NULL), _pmod(NULL), _iSource(SRC_NONE),
                         _idDownload(0), _fInstalled(FALSE)
{
    for (int i = 0; i < WEB_MAX; i++)
    {
        _rgFiles[i].iState = SRC_NONE;
        _rgFiles[i].idDownload = 0;
        _rgFiles[i].pch = NULL;
        _rgFiles[i].cch = 0;
    }
    ZeroMemory(_rghwndPage, sizeof(_rghwndPage));
    _szTitle[0] = TEXT('\0');
    _szDescription[0] = TEXT('\0');
}

BOOL CMoreInfo::Create(HWND hwndParent, BOOL fInstalled)
{
    _fInstalled = fInstalled;

    // The settings are what people come here for
    _iTab = fInstalled ? TAB_SETTINGS : TAB_DETAILS;

    //
    // The tab control and the controls on the pages erase and paint in
    // separate steps.  WS_EX_COMPOSITED collects all of that off screen, so
    // that nobody gets to see the steps while the frame is being sized.
    //
    return _CreateWindow(c_szMoreInfoClass, NULL, 0,
                         WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                         WS_EX_CONTROLPARENT | WS_EX_COMPOSITED,
                         0, 0, hwndParent, NULL) != NULL;
}

void CMoreInfo::_AddPage(int iTab, HWND hwndPage)
{
    _rghwndPage[iTab] = hwndPage;

    // New children go to the bottom of the z-order, which is behind the tabs
    SetWindowPos(hwndPage, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// returns:
//      where the tab is right now, or -1
int CMoreInfo::_FindTab(int iTab)
{
    for (int i = TabCtrl_GetItemCount(_hwndTabs) - 1; i >= 0; i--)
    {
        TCITEM tci = { 0 };
        tci.mask = TCIF_PARAM;
        if (TabCtrl_GetItem(_hwndTabs, i, &tci) && tci.lParam == iTab)
        {
            return i;
        }
    }
    return -1;
}

// Adds a tab, or takes it out.  Does nothing if it is that way already.
void CMoreInfo::_ShowTab(int iTab, BOOL fShow)
{
    // WARNING!  Must be in the same order as the TAB_* values
    static const UINT c_rgids[] =
    {
        IDS_TAB_DETAILS, IDS_TAB_SETTINGS, IDS_TAB_SOURCE, IDS_TAB_CHANGELOG, IDS_TAB_REVIEWS,
        IDS_TAB_ADVANCED, IDS_TAB_LOG
    };
    C_ASSERT(ARRAYSIZE(c_rgids) == TAB_MAX);

    int iItem = _FindTab(iTab);
    if (fShow == (iItem >= 0))
    {
        return;
    }

    if (fShow)
    {
        // Behind all of the ones that come before it
        iItem = 0;
        for (int i = 0; i < iTab; i++)
        {
            iItem += (_FindTab(i) >= 0);
        }

        TCHAR szText[40];
        LoadString(g_hinst, c_rgids[iTab], szText, ARRAYSIZE(szText));
        TCITEM tci = { 0 };
        tci.mask    = TCIF_TEXT | TCIF_PARAM;
        tci.pszText = szText;
        tci.lParam  = iTab;
        TabCtrl_InsertItem(_hwndTabs, iItem, &tci);
    }
    else
    {
        TabCtrl_DeleteItem(_hwndTabs, iItem);
    }

    // It doesn't draw the place where a tab has been before
    InvalidateRect(_hwndTabs, NULL, TRUE);
    _SelectTab();
}

// The one that the user has picked, or the usual one if that isn't there.  He gets it back
// with the next mod that has it.
void CMoreInfo::_SelectTab()
{
    int iItem = _FindTab(_iTab);
    if (iItem < 0)
    {
        iItem = _FindTab(_fInstalled ? TAB_SETTINGS : TAB_DETAILS);
    }
    TabCtrl_SetCurSel(_hwndTabs, max(iItem, 0));
    _ShowCurrentTab();
}

HWND CMoreInfo::_CreateTextPage()
{
    HWND hwnd = CreateControl(WC_EDIT,
                              WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | WS_CLIPSIBLINGS |
                              ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
                              WS_EX_CLIENTEDGE, _hwnd, 0);
    if (hwnd)
    {
        SetWindowFont(hwnd, g_hfontCode, FALSE);
        Edit_HideScrollBars(hwnd);
    }
    return hwnd;
}

HWND CMoreInfo::_CreateButton(UINT ids, UINT idCmd)
{
    HWND hwnd = CreateControl(WC_BUTTON, WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                              0, _hwnd, idCmd);
    if (hwnd)
    {
        TCHAR szText[40];
        LoadString(g_hinst, ids, szText, ARRAYSIZE(szText));
        SetWindowText(hwnd, szText);
    }
    return hwnd;
}

BOOL CMoreInfo::_OnCreate()
{
    _UpdateFont();

    if (!_fInstalled)
    {
        _hwndQueue = _CreateButton(IDS_QUEUEBUTTON, IDM_INFO_QUEUE);
        _hwndInstall = _CreateButton(IDS_INSTALLBUTTON, IDM_INFO_INSTALL);
        if (!_hwndQueue || !_hwndInstall)
        {
            return FALSE;
        }
    }

    // Failure is nonfatal, the text just ends in an ellipsis then
    _hwndTip = CreateWindowEx(WS_EX_TOPMOST, TOOLTIPS_CLASS, NULL,
                              WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                              CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                              _hwnd, NULL, g_hinst, NULL);
    if (_hwndTip)
    {
        TOOLINFO ti = { 0 };
        ti.cbSize   = sizeof(ti);
        ti.uFlags   = TTF_SUBCLASS;
        ti.hwnd     = _hwnd;
        ti.lpszText = (LPTSTR)TEXT("");
        SendMessage(_hwndTip, TTM_ADDTOOL, 0, (LPARAM)&ti);
        SendMessage(_hwndTip, TTM_SETMAXTIPWIDTH, 0, ScaleX(CX_TIP));
    }

    // SetMod shows it, once there is a mod
    _hwndTabs = CreateControl(WC_TABCONTROL, WS_TABSTOP | WS_CLIPSIBLINGS | TCS_MULTILINE,
                              0, _hwnd, IDC_TABS);
    if (!_hwndTabs || !_readme.Create(_hwnd))
    {
        return FALSE;
    }

    SkinTabs_Attach(_hwndTabs);
    Edge_Attach(_readme.GetWindow());
    for (int i = 0; i < WEB_MAX; i++)
    {
        if (!_rgFiles[i].page.Create(_hwnd))
        {
            return FALSE;
        }
        Edge_Attach(_rgFiles[i].page.GetWindow());
    }

    // n.b. TAB goes through them in this order
    _AddPage(TAB_DETAILS, _readme.GetWindow());
    if (_fInstalled)
    {
        if (!_settings.Create(_hwnd, IDD_SETTINGS))
        {
            return FALSE;
        }
        _AddPage(TAB_SETTINGS, _settings.GetWindow());
    }
    _AddPage(TAB_SOURCE, _CreateTextPage());
    _AddPage(TAB_CHANGELOG, _rgFiles[WEB_CHANGELOG].page.GetWindow());
    _AddPage(TAB_REVIEWS, _rgFiles[WEB_REVIEWS].page.GetWindow());
    if (_fInstalled)
    {
        // Uses the same template, the difference is what goes into the form
        if (!_advanced.Create(_hwnd, IDD_SETTINGS) || !_log.Create(_hwnd, IDD_LOG))
        {
            return FALSE;
        }
        _AddPage(TAB_ADVANCED, _advanced.GetWindow());
        _AddPage(TAB_LOG, _log.GetWindow());
    }

    // The log is up to _UpdateLog
    for (int i = 0; i < TAB_MAX; i++)
    {
        if (_rghwndPage[i] && i != TAB_LOG)
        {
            _ShowTab(i, TRUE);
        }
    }
    return TRUE;
}

void CMoreInfo::_SetHeader(LPCTSTR pszTitle, LPCTSTR pszDescription)
{
    if (StrCmp(_szTitle, pszTitle) != 0 || StrCmp(_szDescription, pszDescription) != 0)
    {
        StrCpyN(_szTitle, pszTitle, ARRAYSIZE(_szTitle));
        StrCpyN(_szDescription, pszDescription, ARRAYSIZE(_szDescription));
        InvalidateRect(_hwnd, NULL, TRUE);
    }
}

// returns:
//      the value, pszLabel gets the text in front of it
LPCTSTR CMoreInfo::_GetFact(int iFact, LPTSTR pszLabel, int cchLabel)
{
    // WARNING!  Must be in the same order as the FACT_* values
    const struct
    {
        UINT    ids;
        LPCTSTR psz;
    } rgFacts[] =
    {
        { IDS_COL_AUTHOR,           _pmod->pszAuthor },
        { IDS_COL_VERSION,          _pmod->pszVersion },
        { IDS_FACT_ARCHITECTURE,    _pmod->pszArchitecture },
        { IDS_FACT_IDENTIFIER,      _pmod->pszId },
        { IDS_COL_PROCESSES,        _pmod->pszProcesses },
    };
    C_ASSERT(ARRAYSIZE(rgFacts) == FACT_MAX);

    LoadString(g_hinst, rgFacts[iFact].ids, pszLabel, cchLabel);
    StrCatBuff(pszLabel, TEXT(":"), cchLabel);
    return rgFacts[iFact].psz;
}

BOOL CMoreInfo::_IsTall()
{
    RECT rc;
    GetClientRect(_hwnd, &rc);
    return rc.right < ScaleX(CX_TALLMAX) && rc.bottom >= ScaleX(CY_TALLMIN);
}

void CMoreInfo::_GetHeader(HDC hdc, HEADERLAYOUT *phl)
{
    int cxyMargin = ScaleX(CXY_MARGIN);
    int cxButton = ScaleX(CX_BUTTON);
    int cyButton = ScaleX(CY_BUTTON);
    int cxGap = ScaleX(CX_BUTTONGAP);

    RECT rc;
    GetClientRect(_hwnd, &rc);
    phl->fTall = _IsTall();
    SetRect(&phl->rcTitle, cxyMargin, cxyMargin, rc.right - cxyMargin, cxyMargin + ScaleX(CY_HEADER));
    if (!phl->fTall)
    {
        // The buttons are in the middle of the three lines, which puts their text on the same
        // line as the description
        phl->ptInstall.x = rc.right - cxyMargin - cxButton;
        phl->ptInstall.y = cxyMargin + (ScaleX(CY_HEADER) + ScaleX(CY_FACTS) - cyButton) / 2;
        phl->ptQueue.x   = phl->ptInstall.x - cxGap - cxButton;
        phl->ptQueue.y   = phl->ptInstall.y;
        if (_hwndInstall)
        {
            phl->rcTitle.right = phl->ptQueue.x - cxyMargin;
        }
        phl->rcDescription = phl->rcTitle;
        phl->yFacts = phl->rcTitle.bottom;
        phl->cyFact = ScaleX(CY_FACTS);
        phl->yTabs  = phl->yFacts + phl->cyFact + cxyMargin;
        return;
    }

    TEXTMETRIC tm;
    HFONT hfontOld = SelectFont(hdc, g_hfontUI);
    GetTextMetrics(hdc, &tm);
    phl->rcTitle.bottom = phl->rcTitle.top + tm.tmHeight;
    int y = phl->rcTitle.bottom + ScaleX(CY_LINEGAP);

    // These come first, so that they stay in the same place for every mod
    phl->ptQueue.x   = cxyMargin;
    phl->ptInstall.x = cxyMargin + cxButton + cxGap;
    phl->ptQueue.y   = phl->ptInstall.y = y + ScaleX(CY_LINEGAP);
    if (_hwndInstall)
    {
        y = phl->ptQueue.y + cyButton + cxyMargin;
    }

    RECT rcText = { 0, 0, rc.right - 2 * cxyMargin, 0 };
    if (_szDescription[0])
    {
        DrawText(hdc, _szDescription, -1, &rcText, DT_CALCRECT | DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    }
    SetRect(&phl->rcDescription, cxyMargin, y, rc.right - cxyMargin,
            y + min(rcText.bottom, CDESCRIPTIONLINES * tm.tmHeight));

    phl->yFacts = phl->rcDescription.bottom + ScaleX(CY_LINEGAP);
    phl->cyFact = tm.tmHeight + ScaleX(CY_LINEGAP);
    phl->yTabs  = phl->yFacts + FACT_MAX * phl->cyFact + cxyMargin;
    SelectFont(hdc, hfontOld);
}

// returns:
//      FALSE if the last one doesn't fit
BOOL CMoreInfo::_GetFactRects(HDC hdc, const HEADERLAYOUT *phl, RECT *prgrcLabel, RECT *prgrcValue)
{
    int cxyMargin = ScaleX(CXY_MARGIN);

    RECT rc;
    GetClientRect(_hwnd, &rc);
    int xRight = rc.right - cxyMargin;
    int x = cxyMargin;
    int y = phl->yFacts;

    HFONT hfontOld = SelectFont(hdc, _hfontBold);
    for (int i = 0; i < FACT_MAX; i++)
    {
        TCHAR szLabel[40];
        LPCTSTR pszValue = _GetFact(i, szLabel, ARRAYSIZE(szLabel));
        SIZE sizLabel = { 0 };
        SIZE sizValue = { 0 };
        SelectFont(hdc, _hfontBold);
        GetTextExtentPoint32(hdc, szLabel, lstrlen(szLabel), &sizLabel);
        SelectFont(hdc, g_hfontUI);
        GetTextExtentPoint32(hdc, pszValue, lstrlen(pszValue), &sizValue);

        if (i > 0 && phl->fTall)
        {
            x = cxyMargin;
            y += phl->cyFact;
        }
        else if (i > 0)
        {
            x += ScaleX(CX_FACTGAP);
        }
        prgrcLabel[i].left   = min(x, xRight);
        prgrcLabel[i].right  = min(x + sizLabel.cx, xRight);
        prgrcLabel[i].top    = y;
        prgrcLabel[i].bottom = y + phl->cyFact;

        x += sizLabel.cx + ScaleX(CX_LABELGAP);
        prgrcValue[i] = prgrcLabel[i];
        prgrcValue[i].left  = min(x, xRight);
        prgrcValue[i].right = min(x + sizValue.cx, xRight);
        x += sizValue.cx;
    }
    SelectFont(hdc, hfontOld);

    return x <= xRight;
}

// The tooltip is only there if it has something to add
void CMoreInfo::_UpdateTip()
{
    TOOLINFO ti = { 0 };
    ti.cbSize   = sizeof(ti);
    ti.hwnd     = _hwnd;
    ti.lpszText = (LPTSTR)TEXT("");

    HDC hdc = _pmod ? GetDC(_hwnd) : NULL;
    if (hdc)
    {
        HEADERLAYOUT hl;
        RECT rgrcLabel[FACT_MAX];
        RECT rgrcValue[FACT_MAX];
        _GetHeader(hdc, &hl);
        if (!_GetFactRects(hdc, &hl, rgrcLabel, rgrcValue))
        {
            UnionRect(&ti.rect, &rgrcLabel[FACT_PROCESSES], &rgrcValue[FACT_PROCESSES]);
            ti.lpszText = (LPTSTR)_pmod->pszProcesses;
        }
        ReleaseDC(_hwnd, hdc);
    }

    SendMessage(_hwndTip, TTM_NEWTOOLRECT, 0, (LPARAM)&ti);
    SendMessage(_hwndTip, TTM_UPDATETIPTEXT, 0, (LPARAM)&ti);
}

void CMoreInfo::SetText(LPCTSTR pszTitle, LPCTSTR pszDescription)
{
    _pmod = NULL;
    _idDownload = 0;
    for (int i = 0; i < WEB_MAX; i++)
    {
        _rgFiles[i].idDownload = 0;
    }
    _UpdateTip();
    _SetHeader(pszTitle, pszDescription);
    ShowWindow(_hwndTabs, SW_HIDE);
    _ShowCurrentTab();
}

void CMoreInfo::SetMod(const MODINFO *pmod)
{
    if (pmod == _pmod)
    {
        // A modpack or one of the pages may have changed its settings
        if (_fInstalled)
        {
            _settings.Refresh();
            _advanced.Refresh();
            _UpdateLog();
        }

        // Nobody knew about them before there was a catalog
        if (_rgFiles[WEB_REVIEWS].iState == SRC_NONE && g_catalog.HasReviews(pmod->pszId))
        {
            _InitWebFile(WEB_REVIEWS);
        }
        return;
    }
    _pmod = pmod;

    // n.b. _SetHeader doesn't notice if this is only another version
    InvalidateRect(_hwnd, NULL, TRUE);
    _SetHeader(pmod->pszTitle, pmod->pszDescription);
    _UpdateTip();
    if (_IsTall())
    {
        _Layout();      // where the tabs are depends on the description
    }
    ShowWindow(_hwndTabs, SW_SHOW);
    _InitSource();
    for (int i = 0; i < WEB_MAX; i++)
    {
        _InitWebFile(i);
    }
    _ShowCurrentTab();

    if (_fInstalled)
    {
        _settings.SetMod(pmod);
        _advanced.SetMod(pmod);
        _UpdateLog();
    }
}

//****************************************************************************
//
//  Source code
//
//  The Details and Source Code tabs both come from the same file.
//

// returns:
//      the file that is installed, or the one from the web site if the mod isn't.
//      Those can be different versions.  NULL if we don't have it yet.
const MODSOURCE *CMoreInfo::_GetSource()
{
    return _pmod->psrc ? _pmod->psrc : g_sources.Find(_pmod->pszId);
}

void CMoreInfo::_InitSource()
{
    WCHAR wzPath[256];
    _idDownload = 0;
    if (_GetSource())
    {
        _iSource = SRC_READY;
    }
    else
    {
        _iSource = ModSource_GetPath(_pmod->pszId, wzPath, ARRAYSIZE(wzPath)) ? SRC_WANTED : SRC_NONE;
    }
    _ShowSource();
}

// Gets the file that the current tab needs
void CMoreInfo::_WaitForFiles()
{
    int iTab = _GetCurrentTab();
    int iFile = _GetCurrentWebFile();
    if (_pmod && ((_iSource == SRC_WANTED && (iTab == TAB_DETAILS || iTab == TAB_SOURCE)) ||
                  (iFile >= 0 && _rgFiles[iFile].iState == SRC_WANTED)))
    {
        SetTimer(_hwnd, IDT_SOURCE, SOURCE_DELAY, NULL);
    }
    else
    {
        KillTimer(_hwnd, IDT_SOURCE);
    }
}

void CMoreInfo::_LoadSource()
{
    WCHAR wzPath[256];
    ModSource_GetPath(_pmod->pszId, wzPath, ARRAYSIZE(wzPath));
    _idDownload = Download_Start(_hwnd, MIM_SOURCE, SZ_MODSHOST, wzPath);
    _iSource = _idDownload ? SRC_LOADING : SRC_FAILED;
    _ShowSource();
}

void CMoreInfo::_OnSource(DOWNLOAD *pdl)
{
    // The user may have gone on to another mod
    if (pdl->id == _idDownload)
    {
        _idDownload = 0;
        _iSource = (pdl->pch && g_sources.Add(_pmod->pszId, &pdl->pch, pdl->cch)) ? SRC_READY :
                                                                                    SRC_FAILED;
        _ShowSource();
    }
    Download_Free(pdl);
}

void CMoreInfo::_ShowSource()
{
    HWND hwndSource = _rghwndPage[TAB_SOURCE];
    if (_iSource == SRC_NONE)
    {
        // There is only what we know about the mod already
        TCHAR szFormat[256];
        TCHAR szSource[1024];
        LoadString(g_hinst, IDS_SOURCEFORMAT, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szSource, ARRAYSIZE(szSource), szFormat,
                  _pmod->pszId, _pmod->pszTitle, _pmod->pszDescription,
                  _pmod->pszVersion, _pmod->pszAuthor, _pmod->pszProcesses);
        SetWindowText(hwndSource, szSource);
        _readme.SetMessage(IDS_NOREADME);
    }
    else if (_iSource == SRC_READY)
    {
        const MODSOURCE *pms = _GetSource();
        const char *pch;
        UINT cch;
        if (ModSource_GetReadme(pms, &pch, &cch))
        {
            _readme.SetMarkdown(pch, cch);
        }
        else
        {
            _readme.SetMessage(IDS_NOREADME);
        }

        LPWSTR pwz = ModSource_GetText(pms);
        SetWindowTextW(hwndSource, pwz);
        LocalFree(pwz);
    }
    else
    {
        UINT ids = (_iSource == SRC_FAILED) ? IDS_SOURCEFAILED : IDS_LOADING;
        TCHAR szText[256];
        LoadString(g_hinst, ids, szText, ARRAYSIZE(szText));
        SetWindowText(hwndSource, szText);
        _readme.SetMessage(ids);
    }
}

//****************************************************************************
//
//  Changelog and reviews
//
//  The changelog is always the one of the web site, and has all of the versions in it.
//

// WEB_* value, or -1 if the current tab is another one
int CMoreInfo::_GetCurrentWebFile()
{
    int iTab = _GetCurrentTab();
    return (iTab == TAB_CHANGELOG) ? WEB_CHANGELOG : (iTab == TAB_REVIEWS) ? WEB_REVIEWS : -1;
}

void CMoreInfo::_InitWebFile(int iFile)
{
    WCHAR wzPath[256];
    WEBFILE *pwf = &_rgFiles[iFile];
    char *pchOld = pwf->pch;
    pwf->idDownload = 0;
    pwf->pch = NULL;

    // Only a few of the mods have reviews, and the catalog knows which ones.  For the others
    // the tab would go away as soon as somebody clicks it.
    BOOL fThere = ModSource_GetPath(_pmod->pszId, wzPath, ARRAYSIZE(wzPath)) &&
                  (iFile != WEB_REVIEWS || g_catalog.HasReviews(_pmod->pszId));
    pwf->iState = fThere ? SRC_WANTED : SRC_NONE;

    // n.b. the page has to let go of the old one first
    _ShowWebFile(iFile);
    LocalFree(pchOld);
}

void CMoreInfo::_LoadWebFile(int iFile)
{
    // The id is fine, o.w. this would be SRC_NONE
    WCHAR wzPath[256];
    WEBFILE *pwf = &_rgFiles[iFile];
    wnsprintfW(wzPath, ARRAYSIZE(wzPath), (iFile == WEB_REVIEWS) ? L"/reviews/%s.json" : L"/changelogs/%s.md",
               _pmod->pszId);
    pwf->idDownload = Download_Start(_hwnd, MIM_WEBFILE, SZ_MODSHOST, wzPath);
    pwf->iState = pwf->idDownload ? SRC_LOADING : SRC_FAILED;
    _ShowWebFile(iFile);
}

void CMoreInfo::_OnWebFile(DOWNLOAD *pdl)
{
    for (int i = 0; i < WEB_MAX; i++)
    {
        // The user may have gone on to another mod
        WEBFILE *pwf = &_rgFiles[i];
        if (pdl->id == pwf->idDownload)
        {
            pwf->idDownload = 0;
            pwf->pch = pdl->pch;
            pwf->cch = pdl->cch;
            pdl->pch = NULL;
            pwf->iState = pwf->pch ? SRC_READY : pdl->fNotFound ? SRC_NONE : SRC_FAILED;
            if (i == WEB_REVIEWS && pwf->pch)
            {
                _MakeReviews(pwf);
            }
            _ShowWebFile(i);
        }
    }
    Download_Free(pdl);
}

// Replaces the file with the page
void CMoreInfo::_MakeReviews(WEBFILE *pwf)
{
    CHtml html;
    int cReviews = Reviews_MakePage(pwf->pch, pwf->cch, _pmod->pszId, &html);
    pwf->iState = (cReviews < 0 || !html.IsValid()) ? SRC_FAILED : (cReviews == 0) ? SRC_NONE : SRC_READY;
    LocalFree(pwf->pch);
    pwf->cch = html.GetLength();
    pwf->pch = html.Detach();
}

// The page, and whether there is a tab for it
void CMoreInfo::_ShowWebFile(int iFile)
{
    WEBFILE *pwf = &_rgFiles[iFile];
    BOOL fReviews = (iFile == WEB_REVIEWS);
    if (pwf->iState == SRC_READY && fReviews)
    {
        pwf->page.SetHtml(pwf->pch, pwf->cch);
    }
    else if (pwf->iState == SRC_READY)
    {
        pwf->page.SetMarkdown(pwf->pch, pwf->cch);
    }
    else
    {
        pwf->page.SetMessage((pwf->iState != SRC_FAILED) ? IDS_LOADING :
                             fReviews ? IDS_REVIEWSFAILED : IDS_CHANGELOGFAILED);
    }
    _ShowTab(fReviews ? TAB_REVIEWS : TAB_CHANGELOG, pwf->iState != SRC_NONE);
}

void CMoreInfo::ShowChangelog()
{
    _iTab = TAB_CHANGELOG;
    _SelectTab();
}

void CMoreInfo::_UpdateLog()
{
    const LIBRARYMOD *plm = g_library.GetMod(g_library.FindMod(_pmod));
    int iLogging = plm->psvAdvanced[ADV_LOGGING].iValue;
    _log.SetMod(_pmod->pszId, iLogging);
    _ShowTab(TAB_LOG, iLogging > 0);
}

void CMoreInfo::_EnableButton(HWND hwndButton, BOOL fEnable)
{
    // A disabled window can't have the focus, and won't give it back either
    if (!fEnable && GetFocus() == hwndButton)
    {
        SetFocus(_hwndTabs);
    }
    EnableWindow(hwndButton, fEnable);
}

void CMoreInfo::EnableInstall(BOOL fQueue, BOOL fInstall)
{
    _EnableButton(_hwndQueue, fQueue);
    _EnableButton(_hwndInstall, fInstall);
}

// TAB_* value
int CMoreInfo::_GetCurrentTab()
{
    TCITEM tci = { 0 };
    tci.mask = TCIF_PARAM;
    TabCtrl_GetItem(_hwndTabs, TabCtrl_GetCurSel(_hwndTabs), &tci);
    return (int)tci.lParam;
}

// Only the page of the current tab.  It takes a while for some of them, and this happens all
// the time while the frame is being sized.
void CMoreInfo::_SizePage()
{
    RECT rc;
    GetWindowRect(_hwndTabs, &rc);
    MapWindowRect(HWND_DESKTOP, _hwnd, &rc);
    TabCtrl_AdjustRect(_hwndTabs, FALSE, &rc);
    InflateRect(&rc, -ScaleX(CXY_PAGEMARGIN), -ScaleX(CXY_PAGEMARGIN));
    SetWindowRect(_rghwndPage[_GetCurrentTab()], &rc);
}

void CMoreInfo::_ShowCurrentTab()
{
    // n.b. the frame may have had another size when the user has seen it the last time
    _SizePage();

    int iTab = _GetCurrentTab();
    for (int i = 0; i < TAB_MAX; i++)
    {
        if (_rghwndPage[i])
        {
            // A hidden window can't have the focus, and won't give it back either
            HWND hwndFocus = GetFocus();
            if (_pmod && i != iTab && hwndFocus &&
                (hwndFocus == _rghwndPage[i] || IsChild(_rghwndPage[i], hwndFocus)))
            {
                SetFocus(_hwndTabs);
            }
            ShowWindow(_rghwndPage[i], (_pmod && i == iTab) ? SW_SHOW : SW_HIDE);
        }
    }

    _WaitForFiles();
}

void CMoreInfo::_Layout()
{
    int cxyMargin = ScaleX(CXY_MARGIN);

    RECT rc;
    GetClientRect(_hwnd, &rc);

    HDC hdc = GetDC(_hwnd);
    if (!hdc)
    {
        return;
    }
    HEADERLAYOUT hl;
    _GetHeader(hdc, &hl);
    ReleaseDC(_hwnd, hdc);

    // Everything in the header ends in an ellipsis that depends on the width
    RECT rcHeader = rc;
    if (_pmod)
    {
        rcHeader.bottom = hl.yTabs;
    }
    InvalidateRect(_hwnd, &rcHeader, TRUE);
    _UpdateTip();

    if (_hwndInstall)
    {
        int cx = ScaleX(CX_BUTTON);
        int cy = ScaleX(CY_BUTTON);
        MoveWindow(_hwndInstall, hl.ptInstall.x, hl.ptInstall.y, cx, cy, TRUE);
        MoveWindow(_hwndQueue, hl.ptQueue.x, hl.ptQueue.y, cx, cy, TRUE);
    }

    InflateRect(&rc, -cxyMargin, -cxyMargin);
    rc.top = hl.yTabs;
    SetWindowRect(_hwndTabs, &rc);
    _SizePage();
}

void CMoreInfo::_UpdateFont()
{
    if (_hfontBold)
    {
        DeleteFont(_hfontBold);
    }
    _hfontBold = CreateUIFont(TRUE);
}

void CMoreInfo::_OnPaint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(_hwnd, &ps);
    if (hdc)
    {
        if (_szTitle[0])
        {
            HEADERLAYOUT hl;
            _GetHeader(hdc, &hl);

            const DWORD dwFormat = DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
            int iBkModeOld = SetBkMode(hdc, TRANSPARENT);
            COLORREF clrOld = SetTextColor(hdc, g_skin.GetColor(SKC_PANETEXT));

            HFONT hfontOld = SelectFont(hdc, _hfontBold);
            DrawText(hdc, _szTitle, -1, &hl.rcTitle, dwFormat | DT_TOP);
            SelectFont(hdc, g_hfontUI);
            if (!_pmod)
            {
                // Starts on the same line as the one for a mod, and gets the place of
                // the tabs.  DT_EDITCONTROL leaves out a line that is only partly there.
                RECT rc = hl.rcTitle;
                RECT rcClient;
                GetClientRect(_hwnd, &rcClient);
                TEXTMETRIC tm;
                GetTextMetrics(hdc, &tm);
                rc.bottom = rc.top + ScaleX(CY_HEADER);
                rc.top    = rc.bottom - tm.tmHeight;
                rc.bottom = max(rc.bottom, rcClient.bottom - ScaleX(CXY_MARGIN));
                DrawText(hdc, _szDescription, -1, &rc,
                         DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL | DT_END_ELLIPSIS);
            }
            else
            {
                DrawText(hdc, _szDescription, -1, &hl.rcDescription,
                         hl.fTall ? DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS : dwFormat | DT_BOTTOM);

                RECT rgrcLabel[FACT_MAX];
                RECT rgrcValue[FACT_MAX];
                _GetFactRects(hdc, &hl, rgrcLabel, rgrcValue);
                for (int i = 0; i < FACT_MAX; i++)
                {
                    TCHAR szLabel[40];
                    LPCTSTR pszValue = _GetFact(i, szLabel, ARRAYSIZE(szLabel));
                    SelectFont(hdc, _hfontBold);
                    DrawText(hdc, szLabel, -1, &rgrcLabel[i], dwFormat | DT_BOTTOM);
                    SelectFont(hdc, g_hfontUI);
                    DrawText(hdc, pszValue, -1, &rgrcValue[i], dwFormat | DT_BOTTOM);
                }
            }
            SelectFont(hdc, hfontOld);

            SetTextColor(hdc, clrOld);
            SetBkMode(hdc, iBkModeOld);
        }
        EndPaint(_hwnd, &ps);
    }
}

LRESULT CMoreInfo::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CREATE:
        return _OnCreate() ? 0 : -1;

    case WM_DESTROY:
        if (_hfontBold)
        {
            DeleteFont(_hfontBold);
            _hfontBold = NULL;
        }
        return 0;

    case WM_NCDESTROY:
        // The pages have been destroyed by now
        for (int i = 0; i < WEB_MAX; i++)
        {
            LocalFree(_rgFiles[i].pch);
            _rgFiles[i].pch = NULL;
        }
        break;

    case WM_SIZE:
        _Layout();
        return 0;

    case WM_PAINT:
        _OnPaint();
        return 0;

    case WM_ERASEBKGND:
        return Util_EraseBackground(hwnd, (HDC)wParam);

    case WM_CTLCOLORBTN:
        // The corners of the buttons
        return (LRESULT)g_skin.GetBrush(SKC_PANE);

    case WM_CTLCOLORSTATIC:
        // This comes from the source code, which is read only
        SetTextColor((HDC)wParam, g_skin.GetColor(SKC_LISTTEXT));
        SetBkColor((HDC)wParam, g_skin.GetColor(SKC_LIST));
        return (LRESULT)g_skin.GetBrush(SKC_LIST);

    case WM_SETTINGCHANGE:
        _UpdateFont();
        _Layout();
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;

    case WM_CLOSE:
        //
        // A multiline edit sends this to its parent when the user hits ESC,
        // because it thinks it is in a dialog.  Don't let it destroy us.
        //
        return 0;

    case WM_NEXTDLGCTL:
        NextTabStop(hwnd, wParam, lParam);
        return 0;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDM_INFO_QUEUE || LOWORD(wParam) == IDM_INFO_INSTALL)
        {
            SendCommand(hwnd, LOWORD(wParam));
        }
        return 0;

    case WM_NOTIFY:
        if (((LPNMHDR)lParam)->code == TCN_SELCHANGE)
        {
            // Going to another tab and back is a way to try again
            if (_iSource == SRC_FAILED)
            {
                _iSource = SRC_WANTED;
            }
            for (int i = 0; i < WEB_MAX; i++)
            {
                if (_rgFiles[i].iState == SRC_FAILED)
                {
                    _rgFiles[i].iState = SRC_WANTED;
                }
            }
            _iTab = _GetCurrentTab();
            _ShowCurrentTab();
        }
        return 0;

    case WM_TIMER:
        KillTimer(hwnd, IDT_SOURCE);
        if (_pmod && _GetCurrentWebFile() >= 0)
        {
            if (_rgFiles[_GetCurrentWebFile()].iState == SRC_WANTED)
            {
                _LoadWebFile(_GetCurrentWebFile());
            }
        }
        else if (_pmod && _iSource == SRC_WANTED)
        {
            _LoadSource();
        }
        return 0;

    case MIM_WEBFILE:
        _OnWebFile((DOWNLOAD *)lParam);
        return 0;

    case MIM_SOURCE:
        _OnSource((DOWNLOAD *)lParam);
        return 0;

    default:
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
