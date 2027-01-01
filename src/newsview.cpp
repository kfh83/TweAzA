#include "precomp.h"
#include "views.h"
#include "feed.h"
#include "html.h"
#include "modsrc.h"
#include "resource.h"
#include "util.h"

#define NVM_FEED            (WM_APP + 2)    // from Download_Start

// Coming back to the view after this time loads it again
#define NEWS_AGE            (60 * 60 * 1000)    // ms

// There is a link to the rest if the text is longer than this.  About as much as
// fits into the height in c_szStyles.
#define CCH_LONGCONTENT     600

// WARNING!  Must be in the same order as the FEED_* values
static const struct
{
    LPCWSTR pwzHost;
    LPCWSTR pwzPath;
    UINT    idsTitle;
    LPCSTR  pszId;                  // see c_szStyles
} c_rgFeeds[] =
{
    // NO Localize.  The first one is made from the windhawk-mods repository, but
    // with the names of the mods and without the changes that are not about any.
    { SZ_MODSHOST,      L"/updates.atom",                               IDS_NEWS_MODS,  "mods" },
    { L"github.com",    L"/ramensoftware/windhawk/releases.atom",       IDS_NEWS_APP,   "app" },
};

C_ASSERT(ARRAYSIZE(c_rgFeeds) == CNewsView::FEED_MAX);

// The end of a long text fades out.  That is at a fixed place, so nobody sees it if
// the text is short.
static const char c_szStyles[] =
    "<style>"
    "#mods{float:left;width:63%}#app{float:right;width:34%}"
    "h1{font-size:1.25em;margin:0 0 .6em;padding:3px 6px;color:captiontext;background:activecaption}"
    ".i{margin:0 0 1em;padding:0 6px .6em;border-bottom:1px solid threedlightshadow}"
    ".i h2{font-size:1.1em;margin:0}"
    ".d{margin:0 0 .3em;color:graytext}"
    ".c{position:relative;max-height:9.8em;overflow:hidden}"
    ".c:after{content:'';position:absolute;top:8.4em;left:0;width:100%;height:1.4em;"
    "background:linear-gradient(transparent,window)}"
    ".c h1,.c h2,.c h3,.c h4,.c h5,.c h6{font-size:1em;margin:.4em 0 .2em;padding:0;"
    "color:windowtext;background:none}"
    ".c p,.c ul,.c ol,.c pre,.c table{margin:.2em 0}"
    ".m{margin:.3em 0 0}"
    "</style>";

//****************************************************************************
//
//  CNewsPage
//

// Our own addition to the address of a mod, for the link to the rest of the text
static const WCHAR c_szChangelog[] = L"#changelog";

// returns:
//      FALSE if this isn't the page of a mod
static BOOL _GetModId(LPCWSTR pszUrl, LPWSTR pszId, int cchId, BOOL *pfChangelog)
{
    // NO Localize
    static const WCHAR c_szMods[] = L"https://windhawk.net/mods/";
    if (!pszUrl || StrCmpNIW(pszUrl, c_szMods, ARRAYSIZE(c_szMods) - 1) != 0)
    {
        return FALSE;
    }

    LPCWSTR psz = pszUrl + ARRAYSIZE(c_szMods) - 1;
    int cch = StrCSpnW(psz, L"#");
    if (cch == 0 || cch >= cchId)
    {
        return FALSE;
    }
    StrCpyNW(pszId, psz, cch + 1);
    *pfChangelog = (StrCmpW(psz + cch, c_szChangelog) == 0);

    // This is only here for looking at the characters
    WCHAR wzPath[256];
    return (!psz[cch] || *pfChangelog) && ModSource_GetPath(pszId, wzPath, ARRAYSIZE(wzPath));
}

// n.b. posted, because the control doesn't like to be hidden during its own event
BOOL CNewsPage::v_OnLink(LPCWSTR pszUrl)
{
    WCHAR wzId[256];
    BOOL fChangelog;
    LPTSTR psz = _GetModId(pszUrl, wzId, ARRAYSIZE(wzId), &fChangelog) ? StrDup(wzId) : NULL;
    if (psz && !PostMessage(GetAncestor(_hwnd, GA_ROOT), FM_SHOWMOD, fChangelog, (LPARAM)psz))
    {
        LocalFree(psz);
        psz = NULL;
    }
    return psz != NULL;
}

//****************************************************************************
//
//  CNewsView
//

CNewsView::CNewsView() : CSplitView(NULL, 0, 0), _pszPage(NULL), _fLoaded(FALSE), _dwLoaded(0)
{
    ZeroMemory(_rgFeeds, sizeof(_rgFeeds));
}

BOOL CNewsView::v_OnCreate()
{
    if (!_pane.Create(_hwnd, 0, 0) || !_page.Create(_pane.GetWindow()))
    {
        return FALSE;
    }
    _pane.SetChild(_page.GetWindow());
    ShowWindow(_page.GetWindow(), SW_SHOW);
    _rghwndPane[SP_MAIN] = _pane.GetWindow();
    return TRUE;
}

void CNewsView::_OnDestroy()
{
    for (int i = 0; i < FEED_MAX; i++)
    {
        Feed_Free(_rgFeeds[i].hdpaItems);
        _rgFeeds[i].hdpaItems = NULL;
    }
}

BOOL CNewsView::_IsLoading() const
{
    return _rgFeeds[FEED_MODS].idDownload || _rgFeeds[FEED_APP].idDownload;
}

// What is there stays on the page until there is something newer
void CNewsView::_Load()
{
    if (!_IsLoading())
    {
        _fLoaded = TRUE;
        _dwLoaded = GetTickCount();
        for (int i = 0; i < FEED_MAX; i++)
        {
            _rgFeeds[i].idDownload = Download_Start(_hwnd, NVM_FEED, c_rgFeeds[i].pwzHost, c_rgFeeds[i].pwzPath);
            _rgFeeds[i].fFailed = !_rgFeeds[i].idDownload;
        }
        _UpdatePage();
    }
}

void CNewsView::_OnFeed(DOWNLOAD *pdl)
{
    for (int i = 0; i < FEED_MAX; i++)
    {
        if (_rgFeeds[i].idDownload == pdl->id)
        {
            HDPA hdpaItems = pdl->pch ? Feed_Load(pdl->pch, pdl->cch) : NULL;
            _rgFeeds[i].idDownload = 0;
            _rgFeeds[i].fFailed = !hdpaItems;
            if (hdpaItems)
            {
                Feed_Free(_rgFeeds[i].hdpaItems);
                _rgFeeds[i].hdpaItems = hdpaItems;
            }
            _UpdatePage();
        }
    }
    Download_Free(pdl);
}

//****************************************************************************
//
//  Page
//

static void _AddString(CHtml *phtml, LPCSTR pszBefore, UINT ids, LPCSTR pszAfter)
{
    TCHAR szText[256];
    LoadString(g_hinst, ids, szText, ARRAYSIZE(szText));
    phtml->Add(pszBefore);
    phtml->AddText(szText);
    phtml->Add(pszAfter);
}

// The date in the format that the user likes, and who has made it
static void _AddByline(CHtml *phtml, const FEEDITEM *pfi)
{
    // n.b. these are numbers with something else behind them, that is where
    // StrToInt stops
    TCHAR szDate[80];
    SYSTEMTIME st = { 0 };
    SYSTEMTIME stLocal;
    szDate[0] = TEXT('\0');
    if (pfi->pszDate && lstrlenW(pfi->pszDate) >= 19)
    {
        st.wYear   = (WORD)StrToIntW(pfi->pszDate);
        st.wMonth  = (WORD)StrToIntW(pfi->pszDate + 5);
        st.wDay    = (WORD)StrToIntW(pfi->pszDate + 8);
        st.wHour   = (WORD)StrToIntW(pfi->pszDate + 11);
        st.wMinute = (WORD)StrToIntW(pfi->pszDate + 14);
        if (!SystemTimeToTzSpecificLocalTime(NULL, &st, &stLocal) ||
            !GetDateFormat(LOCALE_USER_DEFAULT, DATE_LONGDATE, &stLocal, NULL, szDate, ARRAYSIZE(szDate)))
        {
            szDate[0] = TEXT('\0');
        }
    }

    TCHAR szFormat[40];
    TCHAR szText[200];
    LoadString(g_hinst, pfi->pszAuthor ? IDS_NEWS_BYLINE : IDS_NEWS_DATE, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, szDate, pfi->pszAuthor);
    phtml->Add("<p class=\"d\">");
    phtml->AddText(szText);
    phtml->Add("</p>");
}

static void _AddItem(CHtml *phtml, const FEEDITEM *pfi)
{
    phtml->Add("<div class=\"i\"><h2>");
    phtml->AddLink(pfi->pszUrl, pfi->pszTitle ? pfi->pszTitle : pfi->pszUrl);
    phtml->Add("</h2>");
    _AddByline(phtml, pfi);
    if (pfi->pszContent)
    {
        phtml->Add("<div class=\"c\">");
        phtml->AddHtml(pfi->pszContent);
        phtml->Add("</div>");
        if (lstrlenW(pfi->pszContent) > CCH_LONGCONTENT)
        {
            WCHAR wzUrl[512];
            WCHAR wzId[256];
            BOOL fChangelog;
            BOOL fMod = _GetModId(pfi->pszUrl, wzId, ARRAYSIZE(wzId), &fChangelog);
            wnsprintfW(wzUrl, ARRAYSIZE(wzUrl), L"%s%s", pfi->pszUrl, c_szChangelog);

            TCHAR szText[40];
            LoadString(g_hinst, IDS_NEWS_MORE, szText, ARRAYSIZE(szText));
            phtml->Add("<p class=\"m\">");
            phtml->AddLink(fMod ? wzUrl : pfi->pszUrl, szText);
            phtml->Add("</p>");
        }
    }
    phtml->Add("</div>");
}

void CNewsView::_UpdatePage()
{
    CHtml html;
    html.Add(c_szStyles);
    for (int i = 0; i < FEED_MAX; i++)
    {
        const NEWSFEED *pnf = &_rgFeeds[i];
        html.Add("<div id=\"");
        html.Add(c_rgFeeds[i].pszId);
        html.Add("\">");
        _AddString(&html, "<h1>", c_rgFeeds[i].idsTitle, "</h1>");
        if (pnf->fFailed)
        {
            _AddString(&html, "<p>", IDS_NEWS_FAILED, "</p>");
        }
        else if (!pnf->hdpaItems)
        {
            _AddString(&html, "<p>", IDS_LOADING, "</p>");
        }
        for (int j = 0; pnf->hdpaItems && j < DPA_GetPtrCount(pnf->hdpaItems); j++)
        {
            _AddItem(&html, (const FEEDITEM *)DPA_GetPtr(pnf->hdpaItems, j));
        }
        html.Add("</div>");
    }

    // The page needs it for as long as it is there, and has to get the new one
    // before the old one goes away
    if (html.IsValid())
    {
        UINT cch = html.GetLength();
        char *psz = html.Detach();
        _page.SetHtml(psz, cch);
        LocalFree(_pszPage);
        _pszPage = psz;
    }
    SendMessage(GetParent(_hwnd), FM_UPDATESTATUS, 0, 0);
}

//****************************************************************************
//
//  CSplitView overrides
//

void CNewsView::v_GetStatusText(LPTSTR pszText, int cchText)
{
    if (_IsLoading() || !_fLoaded)
    {
        LoadString(g_hinst, IDS_LOADING, pszText, cchText);
    }
    else
    {
        int cItems = _rgFeeds[FEED_MODS].hdpaItems ? DPA_GetPtrCount(_rgFeeds[FEED_MODS].hdpaItems) : 0;
        TCHAR szFormat[80];
        LoadString(g_hinst, (cItems > 0) ? IDS_STATUS_NEWS : IDS_STATUS_NONEWS, szFormat, ARRAYSIZE(szFormat));

        // n.b. only the first one has something to format
        wnsprintf(pszText, cchText, szFormat, cItems);
    }
}

void CNewsView::v_SetFocus()
{
    SetFocus(_page.GetWindow());
}

BOOL CNewsView::v_IsCommandEnabled(UINT idCmd)
{
    return idCmd == IDM_VIEW_REFRESH && !_IsLoading();
}

BOOL CNewsView::v_OnCommand(UINT idCmd)
{
    if (idCmd != IDM_VIEW_REFRESH)
    {
        return FALSE;
    }
    _Load();
    return TRUE;
}

LRESULT CNewsView::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_WINDOWPOSCHANGED:
        // Not before somebody wants to see it.  n.b. the frame shows us with
        // SetWindowPos, there is no WM_SHOWWINDOW for that.
        if ((((const WINDOWPOS *)lParam)->flags & SWP_SHOWWINDOW) &&
            (!_fLoaded || GetTickCount() - _dwLoaded > NEWS_AGE))
        {
            _Load();
        }
        break;

    case WM_DESTROY:
        _OnDestroy();
        return 0;

    case WM_NCDESTROY:
        // The page has been destroyed by now
        LocalFree(_pszPage);
        _pszPage = NULL;
        break;

    case NVM_FEED:
        _OnFeed((DOWNLOAD *)lParam);
        return 0;

    default:
        break;
    }

    return CSplitView::v_WndProc(hwnd, uMsg, wParam, lParam);
}
