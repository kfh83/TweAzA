#include "precomp.h"
#include "frame.h"
#include "about.h"
#include "columns.h"
#include "editor.h"
#include "filesdlg.h"
#include "library.h"
#include "options.h"
#include "queue.h"
#include "resource.h"
#include "skin.h"
#include "skinart.h"
#include "util.h"
#include "windhawk.h"

#define CX_FRAME            920     // all of these are at 96 DPI
#define CY_FRAME            660
#define CX_FRAMEMIN         250     // not everything is there anymore at this size, see
#define CY_FRAMEMIN         220     // CMenuBar::SetCompact and CSplitView::_GetPaneRects
#define CX_QUICKSEARCH      186
#define CX_QUICKSEARCHMIN   80      // with less than this there is none
#define CX_BANDBORDERS      12      // around the two bands in that row
#define CX_QUICKSEARCHGAP   6       // between the edit and the edge of the frame
#define CX_CONNECTIONPART   120
#define CX_VIEWPART         175
#define CX_UPDATESPART      135
#define CX_PROGRESSPART     80
#define CX_ENGINEPART       105
#define CX_NOWINDHAWKPART   165     // the same one, there is more to say then
#define CX_ENGINEICONPART   40      // what is always left of it, next to the size grip
#define CX_STATUSTEXT       2       // in front of the text, same as the status bar does it

// NO Localize: where Help > Discuss goes
static const TCHAR c_szDiscussUrl[] = TEXT("https://windhawk.net/links");

#define FM_TRAY             (WM_APP + 9)    // from the icon in the notification area

#define FM_MODSCHANGED      (WM_APP + 10)   // from Windhawk_Watch
#define FM_CONNECTION       (WM_APP + 18)   // from Download_SetNotify
#define FM_OPENFILE         (WM_APP + 20)   // posted, there is something in _pszOpenFile
#define FM_CHECKWINDHAWK    (WM_APP + 21)   // posted, once at the start
#define FM_APPUPDATE        (WM_APP + 22)   // from Update_Check
#define FM_OFFERUPDATE      (WM_APP + 23)   // posted, this may be a good time for it

// NO Localize
static const TCHAR c_szWindhawkUrl[] = TEXT("https://windhawk.net/");

// NO Localize: for our setup program
#define SZ_SETUPARGUMENTS   TEXT("/WINDHAWK")

// Restarting Windhawk takes a while
#define IDT_ENGINE          1
#define ENGINE_DELAY        3000    // ms

// Windhawk changes a mod in many small steps, wait until it is done
#define IDT_MODS            2
#define MODS_DELAY          1000    // ms

// Nobody has to know forever that there are no updates
#define IDT_UPDATES         3
#define UPDATES_DELAY       5000    // ms

// How long to wait before we look if the web site is still there.  Trying again while
// it isn't costs nobody anything.
#define IDT_PING            4
#define PING_DELAY          60000   // ms
#define PING_RETRYDELAY     15000

// For a new version of TweAzA.  The first time is right at the start, but with the icon in
// the notification area we can be running for weeks.
#define IDT_APPUPDATE       5
#define APPUPDATE_DELAY     (24 * 60 * 60 * 1000)   // ms

const TCHAR c_szFrameClass[] = TEXT("TweAzAFrame");

//---------------------------------------------------------------------------
// Toolbars
//---------------------------------------------------------------------------
#define BTNS_PUSHTEXT       (BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT)
#define BTNS_CHECKTEXT      (BTNS_CHECK | BTNS_AUTOSIZE | BTNS_SHOWTEXT)
#define BTNS_RADIOTEXT      (BTNS_CHECKGROUP | BTNS_AUTOSIZE | BTNS_SHOWTEXT)

static const TOOLDEF c_rgtdPlaces[] =
{
    { IDM_VIEW_NEWS,        IDS_NEWS,           II_NEWS,        BTNS_RADIOTEXT },
    { IDM_VIEW_MODS,        IDS_MYWINDHAWK,     II_MYWINDHAWK,  BTNS_RADIOTEXT },
    { IDM_VIEW_SEARCH,      IDS_SEARCH,         II_SEARCH,      BTNS_RADIOTEXT },
    { IDM_VIEW_QUEUE,       IDS_QUEUECOUNT,     II_QUEUE,       BTNS_RADIOTEXT },
};

static const TOOLDEF c_rgtdNews[] =
{
    { IDM_VIEW_REFRESH,     IDS_REFRESH,        II_REFRESH,     BTNS_PUSHTEXT },
};

static const TOOLDEF c_rgtdMods[] =
{
    { IDM_FILE_NEWMOD,      IDS_NEWMOD,         II_NEWMOD,      BTNS_PUSHTEXT },
    { IDM_MOD_EDIT,         IDS_EDIT,           II_EDIT,        BTNS_PUSHTEXT },
    { IDM_MOD_FORK,         IDS_FORK,           II_FORK,        BTNS_PUSHTEXT },    // see _UpdateButtons
    { IDM_MOD_COMPILE,      IDS_COMPILE,        II_COMPILE,     BTNS_PUSHTEXT },
    { IDM_MOD_REMOVE,       IDS_REMOVE,         II_REMOVE,      BTNS_PUSHTEXT },
    { 0,                    0,                  0,              BTNS_SEP },
    { IDM_VIEW_LEFTPANE,    IDS_FOLDERS,        II_FOLDER,      BTNS_CHECKTEXT },
    { IDM_VIEW_MOREINFO,    IDS_MOREINFO,       II_INFO,        BTNS_CHECKTEXT },
    { 0,                    0,                  0,              BTNS_SEP },
    { IDM_TOOLS_UPDATEALL,  IDS_UPDATEALL,      II_UPDATE,      BTNS_PUSHTEXT },
    { 0,                    0,                  0,              BTNS_SEP },
    { IDM_PACK_NEW,         IDS_NEWPACK,        II_NEWPACK,     BTNS_PUSHTEXT },
};

static const TOOLDEF c_rgtdSearch[] =
{
    { IDM_FILE_NEWSEARCH,   IDS_NEWSEARCH,      II_NEWSEARCH,   BTNS_PUSHTEXT },
    { IDM_MOD_QUEUE,        IDS_ADDTOQUEUE,     II_ADDTOQUEUE,  BTNS_PUSHTEXT },
    { IDM_MOD_INSTALL,      IDS_INSTALLNOW,     II_INSTALL,     BTNS_PUSHTEXT },
    { IDM_MOD_FORK,         IDS_FORK,           II_FORK,        BTNS_PUSHTEXT },
    { 0,                    0,                  0,              BTNS_SEP },
    { IDM_VIEW_LEFTPANE,    IDS_SEARCHFIELD,    II_SEARCHFIELD, BTNS_CHECKTEXT },
    { IDM_VIEW_MOREINFO,    IDS_MOREINFO,       II_INFO,        BTNS_CHECKTEXT },
};

static const TOOLDEF c_rgtdQueue[] =
{
    { IDM_QUEUE_START,      IDS_START,          II_START,       BTNS_PUSHTEXT },
    { IDM_QUEUE_STOP,       IDS_STOP,           II_STOP,        BTNS_PUSHTEXT },
    { 0,                    0,                  0,              BTNS_SEP },
    { IDM_QUEUE_MOVEUP,     IDS_MOVEUP,         II_MOVEUP,      BTNS_PUSHTEXT },
    { IDM_QUEUE_MOVEDOWN,   IDS_MOVEDOWN,       II_MOVEDOWN,    BTNS_PUSHTEXT },
    { IDM_QUEUE_REMOVE,     IDS_REMOVE,         II_REMOVE,      BTNS_PUSHTEXT },
    { 0,                    0,                  0,              BTNS_SEP },
    { IDM_QUEUE_RETRY,      IDS_RETRY,          II_RETRY,       BTNS_PUSHTEXT },
    { IDM_QUEUE_CLEAR,      IDS_CLEARFINISHED,  II_CLEAR,       BTNS_PUSHTEXT },
};

// WARNING!  Must be in the same order as the VIEW_* values
static const struct
{
    const TOOLDEF   *ptd;
    int             ctd;
    UINT            idsTitle;       // for the title bar
    LPCTSTR         pszHideLeft;    // options for the panes that the user can close, or
    LPCTSTR         pszHideInfo;    // NULL.  SP_SIDE and SP_INFO.
} c_rgViewTools[] =
{
    { c_rgtdNews,       ARRAYSIZE(c_rgtdNews),      IDS_NEWS },
    { c_rgtdMods,       ARRAYSIZE(c_rgtdMods),      IDS_MYWINDHAWK, SZ_OPTHIDEFOLDERS,  SZ_OPTHIDEMODINFO },
    { c_rgtdSearch,     ARRAYSIZE(c_rgtdSearch),    IDS_SEARCH,     SZ_OPTHIDEFORM,     SZ_OPTHIDESEARCHINFO },
    { c_rgtdQueue,      ARRAYSIZE(c_rgtdQueue),     IDS_QUEUE },
};

C_ASSERT(ARRAYSIZE(c_rgViewTools) == VIEW_MAX);
C_ASSERT(IDM_VIEW_QUEUE - IDM_VIEW_NEWS == VIEW_QUEUE);

// Commands that are up to v_IsCommandEnabled of the current view
static const UINT c_rgidViewCommands[] =
{
    IDM_VIEW_REFRESH,
    IDM_MOD_TOGGLE,
    IDM_MOD_EDIT,
    IDM_MOD_FORK,
    IDM_MOD_COMPILE,
    IDM_MOD_REMOVE,
    IDM_MOD_UPDATE,
    IDM_MOD_VERSIONS,
    IDM_MOD_HOLD,
    IDM_MOD_QUEUE,
    IDM_MOD_INSTALL,
    IDM_INFO_QUEUE,
    IDM_INFO_INSTALL,
    IDM_PACK_INSTALL,
    IDM_PACK_OPEN,
    IDM_PACK_NEWWITHMOD,
    IDM_PACK_EDIT,
    IDM_PACK_EXPORT,
    IDM_PACK_DELETE,
    IDM_PACK_ENABLE,
    IDM_PACK_DISABLE,
    IDM_PACK_ENABLEONLY,
    IDM_PACK_UPDATE,
    IDM_PACK_RESTORE,
    IDM_QUEUE_MOVEUP,
    IDM_QUEUE_MOVEDOWN,
    IDM_QUEUE_REMOVE,
    IDM_QUEUE_RETRY,
    IDM_QUEUE_DETAILS,
    IDM_QUEUE_CLEAR,
};

static BOOL IsViewCommand(UINT idCmd)
{
    if (idCmd >= IDM_PACK_FIRST && idCmd <= IDM_PACK_LAST)
    {
        return TRUE;
    }

    for (int i = 0; i < ARRAYSIZE(c_rgidViewCommands); i++)
    {
        if (c_rgidViewCommands[i] == idCmd)
        {
            return TRUE;
        }
    }
    return FALSE;
}

CFrame::CFrame() : _hwndRebar(NULL), _hwndPlaces(NULL), _hwndTools(NULL),
                   _hwndQuickSearch(NULL), _hwndStatus(NULL), _hwndProgress(NULL),
                   _fUpdates(FALSE), _idConnection(IDI_NOTCONNECTED), _fPingDue(FALSE),
                   _iEngine(WHS_NOTINSTALLED), _fFramed(FALSE), _fRegion(FALSE), _fActive(FALSE),
                   _iHotButton(-1), _iPressedButton(-1), _cxTitle(0), _fHideMenu(FALSE),
                   _fMenuActive(FALSE), _pszOpenFile(NULL), _hwndFocus(NULL), _fWatching(FALSE),
                   _fShown(FALSE), _nFirstShow(SW_SHOWNORMAL), _fQuiet(FALSE), _idAppUpdate(0),
                   _fOfferUpdate(FALSE), _iView(-1)
{
    ZeroMemory(&_au, sizeof(_au));
    _szHelp[0] = TEXT('\0');
    ZeroMemory(_rgszPart, sizeof(_rgszPart));
    ZeroMemory(_rgidIcon, sizeof(_rgidIcon));
    ZeroMemory(&_rcUpdates, sizeof(_rcUpdates));
    ZeroMemory(_rghicon, sizeof(_rghicon));
    ZeroMemory(_rghiconStatus, sizeof(_rghiconStatus));
    _rgpView[VIEW_NEWS]    = &_viewNews;
    _rgpView[VIEW_MODS]    = &_viewMods;
    _rgpView[VIEW_SEARCH]  = &_viewSearch;
    _rgpView[VIEW_QUEUE]   = &_viewQueue;
}

BOOL CFrame::Create(int nCmdShow, BOOL fBackground)
{
    TCHAR szTitle[80];
    LoadString(g_hinst, IDS_APPTITLE, szTitle, ARRAYSIZE(szTitle));

    // O.w. the window starts out with the frame of the system
    _fFramed = g_skin.HasGroup(SKG_FRAME);

    // The menu is in the rebar
    if (!_CreateWindow(c_szFrameClass, szTitle, 0,
                       WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 0,
                       ScaleX(CX_FRAME), ScaleX(CY_FRAME), NULL, NULL))
    {
        return FALSE;
    }

    // n.b. a task can ask for any kind of window
    _nFirstShow = _LoadPlacement(fBackground ? SW_SHOWNORMAL : nCmdShow);
    _fQuiet = (fBackground && _tray.IsVisible());
    if (!_fQuiet)
    {
        _ShowFirst(_nFirstShow);
        UpdateWindow(_hwnd);
    }
    return TRUE;
}

void CFrame::_ShowFirst(int nCmdShow)
{
    _fShown = TRUE;
    ShowWindow(_hwnd, nCmdShow);
    PostMessage(_hwnd, FM_CHECKWINDHAWK, 0, 0);
}

void CFrame::OpenFile(LPCTSTR pszPath)
{
    LocalFree(_pszOpenFile);
    _pszOpenFile = StrDup(pszPath);
    PostMessage(_hwnd, FM_OPENFILE, 0, 0);
}

// n.b. the message comes again when a dialog or a menu is gone
void CFrame::_OpenNextFile()
{
    if (_pszOpenFile && !_IsBusy())
    {
        LPTSTR pszPath = _pszOpenFile;
        _pszOpenFile = NULL;
        _SetView(VIEW_MODS);
        _viewMods.ImportPacks(pszPath);
        LocalFree(pszPath);
    }
}

// The newest version of Windhawk that we know everything about, also in IDS_NEWWINDHAWK
static const int c_iKnownMajor = 2;
static const int c_iKnownMinor = 0;

// Most of what we do makes no sense without it
void CFrame::_CheckWindhawk()
{
    int rgiVersion[CWINDHAWKVERSION];
    if (Windhawk_GetStatus() == WHS_NOTINSTALLED)
    {
        _OfferWindhawk();
    }
    else if (Windhawk_GetVersion(rgiVersion) &&
             (rgiVersion[0] > c_iKnownMajor || (rgiVersion[0] == c_iKnownMajor && rgiVersion[1] > c_iKnownMinor)))
    {
        // Only once for every version
        TCHAR szVersion[40];
        TCHAR szKnown[40];
        wnsprintf(szVersion, ARRAYSIZE(szVersion), TEXT("%d.%d.%d"), rgiVersion[0], rgiVersion[1], rgiVersion[2]);
        UserOption_ReadText(SZ_OPTNEWWINDHAWK, szKnown, ARRAYSIZE(szKnown));
        if (StrCmp(szVersion, szKnown) != 0)
        {
            UserOption_WriteText(SZ_OPTNEWWINDHAWK, szVersion);
            ShowMessage(_hwnd, IDS_NEWWINDHAWK, szVersion);
        }
    }
}

// If we were not installed by our own setup program there is only the web site
void CFrame::_OfferWindhawk()
{
    TCHAR szSetup[MAX_PATH];
    BOOL fSetup = Update_GetSetupPath(szSetup);

    TCHAR szText[256];
    LoadString(g_hinst, fSetup ? IDS_INSTALLWINDHAWK : IDS_GETWINDHAWK, szText, ARRAYSIZE(szText));
    if (ShowMessageText(_hwnd, szText, MB_YESNO) != IDYES)
    {
        return;
    }
    if (!fSetup)
    {
        ShellExecute(_hwnd, NULL, c_szWindhawkUrl, NULL, NULL, SW_SHOWNORMAL);
    }
    else if ((INT_PTR)ShellExecute(_hwnd, NULL, szSetup, SZ_SETUPARGUMENTS, NULL, SW_SHOWNORMAL) > 32)
    {
        // It starts us again when it is done
        _OnCommand(IDM_FILE_EXIT);
    }
}

// By ourselves, so nobody gets to know if it doesn't work.  The next one is a day later.
void CFrame::_CheckAppUpdate()
{
    SetTimer(_hwnd, IDT_APPUPDATE, APPUPDATE_DELAY, NULL);
    if (!_idAppUpdate && !UserOption_Read(SZ_OPTNOAPPUPDATES, FALSE))
    {
        _idAppUpdate = Update_Check(_hwnd, FM_APPUPDATE);
    }
}

void CFrame::_OnAppUpdate(DOWNLOAD *pdl)
{
    if (pdl->id == _idAppUpdate)
    {
        _idAppUpdate = 0;
        _fOfferUpdate = (Update_Read(pdl, &_au) == AU_AVAILABLE && !Update_IsSkipped(&_au));
        _OfferAppUpdate();
    }
    Download_Free(pdl);
}

// n.b. the message comes again when something of this changes
void CFrame::_OfferAppUpdate()
{
    if (_fOfferUpdate && !_IsBusy() && IsWindowVisible(_hwnd) && !IsIconic(_hwnd) &&
        g_queue.GetStartedCount() == 0)
    {
        APPUPDATE au = _au;
        _ShowAppUpdate(&au);
    }
}

// pau is NULL if the user wants to know whether there is one
void CFrame::_ShowAppUpdate(const APPUPDATE *pau)
{
    _fOfferUpdate = FALSE;
    if (Update_Show(_hwnd, pau))
    {
        _OnCommand(IDM_FILE_EXIT);
    }
}

// What SZ_OPTWINDOW has
typedef struct tagFRAMEPLACEMENT
{
    RECT    rcNormal;               // from WINDOWPLACEMENT, also if it is maximized
    BOOL    fZoomed;
} FRAMEPLACEMENT;

// Puts the window where it was the last time.
//
// returns:
//      how to show it
int CFrame::_LoadPlacement(int nCmdShow)
{
    FRAMEPLACEMENT fp;
    WINDOWPLACEMENT wp = { sizeof(wp) };
    if (!UserOption_ReadData(SZ_OPTWINDOW, &fp, sizeof(fp)) || IsRectEmpty(&fp.rcNormal) ||
        !GetWindowPlacement(_hwnd, &wp))
    {
        return nCmdShow;
    }

    // The monitor may be gone, or have another size.  Nobody can move a window without
    // its title bar, so only use the size then.
    RECT rcTitle = fp.rcNormal;
    rcTitle.bottom = rcTitle.top + GetSystemMetrics(SM_CYCAPTION);
    InflateRect(&rcTitle, -(rcTitle.right - rcTitle.left) / 4, 0);
    if (!MonitorFromRect(&rcTitle, MONITOR_DEFAULTTONULL))
    {
        OffsetRect(&fp.rcNormal, wp.rcNormalPosition.left - fp.rcNormal.left,
                   wp.rcNormalPosition.top - fp.rcNormal.top);
    }
    wp.rcNormalPosition = fp.rcNormal;
    wp.showCmd = SW_HIDE;
    SetWindowPlacement(_hwnd, &wp);

    // A shortcut can ask for something else than the usual
    return (fp.fZoomed && (nCmdShow == SW_SHOWNORMAL || nCmdShow == SW_SHOWDEFAULT)) ?
           SW_SHOWMAXIMIZED : nCmdShow;
}

// n.b. the window may be minimized, or only the icon in the notification area
void CFrame::_SavePlacement()
{
    WINDOWPLACEMENT wp = { sizeof(wp) };
    if (_fShown && GetWindowPlacement(_hwnd, &wp))
    {
        FRAMEPLACEMENT fp;
        fp.rcNormal = wp.rcNormalPosition;
        fp.fZoomed = IsIconic(_hwnd) ? (wp.flags & WPF_RESTORETOMAXIMIZED) != 0 : IsZoomed(_hwnd) != 0;

        // Failure is nonfatal, the window is just somewhere else the next time
        UserOption_WriteData(SZ_OPTWINDOW, &fp, sizeof(fp));
    }
}

//****************************************************************************
//
//  Toolbars and status bar
//

HWND CFrame::_CreateToolbar(UINT id, HIMAGELIST himl)
{
    //
    // Created as a child of the frame rather than the rebar, because a toolbar
    // sends its notifications to the window it was created with.
    //
    HWND hwndTB = CreateControl(TOOLBARCLASSNAME,
                                WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS |
                                TBSTYLE_FLAT | TBSTYLE_LIST | TBSTYLE_TOOLTIPS |
                                CCS_NODIVIDER | CCS_NORESIZE | CCS_NOPARENTALIGN,
                                0, _hwnd, id);
    if (hwndTB)
    {
        SendMessage(hwndTB, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
        SendMessage(hwndTB, TB_SETEXTENDEDSTYLE, 0,
                    TBSTYLE_EX_MIXEDBUTTONS | TBSTYLE_EX_HIDECLIPPEDBUTTONS |
                    TBSTYLE_EX_DOUBLEBUFFER);
        SendMessage(hwndTB, TB_SETIMAGELIST, 0, (LPARAM)himl);
    }
    return hwndTB;
}

//***   CFrame::_SetButtonText
// NOTES
//  This sets the text of the button itself.  Strings that are added with
//  TB_ADDSTRING stay around until the toolbar is destroyed, and we come through
//  here every time the user switches views or changes the queue.
void CFrame::_SetButtonText(HWND hwndTB, UINT idCmd, UINT ids)
{
    TCHAR szFormat[80];
    TCHAR szText[80];
    LoadString(g_hinst, ids, szFormat, ARRAYSIZE(szFormat));

    // n.b. only the Queue button has something to format
    wnsprintf(szText, ARRAYSIZE(szText), szFormat, g_queue.GetCount());

    TBBUTTONINFO tbbi = { 0 };
    tbbi.cbSize  = sizeof(tbbi);
    tbbi.dwMask  = TBIF_TEXT;
    tbbi.pszText = szText;
    SendMessage(hwndTB, TB_SETBUTTONINFO, idCmd, (LPARAM)&tbbi);

    if (hwndTB == _hwndPlaces && g_skin.HasGroup(SKG_TABS))
    {
        // The toolbar only knows how wide its own buttons are, and goes back to that
        // for every new text
        tbbi.dwMask = TBIF_SIZE;
        tbbi.cx = (WORD)g_skin.GetTabWidth((HIMAGELIST)SendMessage(hwndTB, TB_GETIMAGELIST, 0, 0), szText);
        SendMessage(hwndTB, TB_SETBUTTONINFO, idCmd, (LPARAM)&tbbi);
    }
}

void CFrame::_SetButtons(HWND hwndTB, const TOOLDEF *ptd, int ctd)
{
    SetWindowRedraw(hwndTB, FALSE);

    while (SendMessage(hwndTB, TB_DELETEBUTTON, 0, 0))
    {
        // keep going until they are all gone
    }

    BOOL fTabs = (hwndTB == _hwndPlaces && g_skin.HasGroup(SKG_TABS));
    for (int i = 0; i < ctd; i++)
    {
        TBBUTTON tbb = { 0 };
        tbb.iBitmap   = ptd[i].iImage;      // 0 is the default width for a separator
        tbb.idCommand = ptd[i].idCmd;
        tbb.fsState   = TBSTATE_ENABLED;
        tbb.fsStyle   = (BYTE)(fTabs ? ptd[i].fsStyle & ~BTNS_AUTOSIZE : ptd[i].fsStyle);
        tbb.iString   = -1;
        SendMessage(hwndTB, TB_ADDBUTTONS, 1, (LPARAM)&tbb);

        if (ptd[i].idCmd)
        {
            _SetButtonText(hwndTB, ptd[i].idCmd, ptd[i].ids);
        }
    }

    SendMessage(hwndTB, TB_AUTOSIZE, 0, 0);
    SetWindowRedraw(hwndTB, TRUE);
    InvalidateRect(hwndTB, NULL, TRUE);
}

void CFrame::_AddBand(int iBand, UINT id, HWND hwndChild, UINT fStyle, LPCTSTR pszText)
{
    REBARBANDINFO rbbi = { 0 };
    rbbi.cbSize    = sizeof(rbbi);
    rbbi.fMask     = RBBIM_ID | RBBIM_STYLE | RBBIM_CHILD;
    rbbi.fStyle    = fStyle | RBBS_NOGRIPPER;
    rbbi.wID       = id;
    rbbi.hwndChild = hwndChild;
    if (pszText)
    {
        rbbi.fMask  |= RBBIM_TEXT;
        rbbi.lpText  = (LPTSTR)pszText;
    }
    SendMessage(_hwndRebar, RB_INSERTBAND, iBand, (LPARAM)&rbbi);
}

// returns:
//      how wide the toolbar has to be for all of its buttons
static int _GetToolbarWidth(HWND hwndTB)
{
    // n.b. TB_GETMAXSIZE doesn't know the indent of a skin.  This fails for a button that
    // is hidden.
    RECT rc;
    for (int i = (int)SendMessage(hwndTB, TB_BUTTONCOUNT, 0, 0) - 1; i >= 0; i--)
    {
        if (SendMessage(hwndTB, TB_GETITEMRECT, i, (LPARAM)&rc))
        {
            return rc.right;
        }
    }
    return 0;
}

// The rebar adds a button for the rest if a toolbar gets less than this.  Call it after every
// change of the buttons.
void CFrame::_UpdateOverflow()
{
    const struct
    {
        UINT    id;
        HWND    hwndTB;
    } rgBands[] =
    {
        { BAND_PLACES,  _hwndPlaces },
        { BAND_TOOLS,   _hwndTools },
    };
    for (int i = 0; i < ARRAYSIZE(rgBands); i++)
    {
        WPARAM iBand = SendMessage(_hwndRebar, RB_IDTOINDEX, rgBands[i].id, 0);
        UINT cxIdeal = _GetToolbarWidth(rgBands[i].hwndTB);
        REBARBANDINFO rbbi = { 0 };
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask  = RBBIM_IDEALSIZE;
        if (SendMessage(_hwndRebar, RB_GETBANDINFO, iBand, (LPARAM)&rbbi) && rbbi.cxIdeal != cxIdeal)
        {
            rbbi.cxIdeal = cxIdeal;
            SendMessage(_hwndRebar, RB_SETBANDINFO, iBand, (LPARAM)&rbbi);
        }
    }
}

// A menu with the buttons that there is no room for
void CFrame::_ShowOverflow(const NMREBARCHEVRON *pnmrc)
{
    HWND hwndTB = (pnmrc->wID == BAND_PLACES) ? _hwndPlaces : _hwndTools;
    HMENU hmenu = CreatePopupMenu();
    if (!hmenu)
    {
        return;
    }

    RECT rcClient;
    GetClientRect(hwndTB, &rcClient);
    BOOL fSeparator = FALSE;
    int cButtons = (int)SendMessage(hwndTB, TB_BUTTONCOUNT, 0, 0);
    for (int i = 0; i < cButtons; i++)
    {
        TBBUTTON tbb;
        RECT rc;
        if (!SendMessage(hwndTB, TB_GETBUTTON, i, (LPARAM)&tbb) || (tbb.fsState & TBSTATE_HIDDEN) ||
            !SendMessage(hwndTB, TB_GETITEMRECT, i, (LPARAM)&rc) || rc.right <= rcClient.right)
        {
            continue;
        }
        if (tbb.fsStyle & BTNS_SEP)
        {
            // Not as the first or the last one
            fSeparator = GetMenuItemCount(hmenu) > 0;
            continue;
        }
        if (fSeparator)
        {
            AppendMenu(hmenu, MF_SEPARATOR, 0, NULL);
            fSeparator = FALSE;
        }

        TCHAR szText[80];
        TBBUTTONINFO tbbi = { 0 };
        tbbi.cbSize  = sizeof(tbbi);
        tbbi.dwMask  = TBIF_TEXT;
        tbbi.pszText = szText;
        tbbi.cchText = ARRAYSIZE(szText);
        szText[0] = TEXT('\0');
        SendMessage(hwndTB, TB_GETBUTTONINFO, tbb.idCommand, (LPARAM)&tbbi);
        AppendMenu(hmenu, MF_STRING | ((tbb.fsState & TBSTATE_ENABLED) ? MF_ENABLED : MF_GRAYED) |
                          ((tbb.fsState & TBSTATE_CHECKED) ? MF_CHECKED : MF_UNCHECKED),
                   tbb.idCommand, szText);
    }

    TPMPARAMS tpm;
    tpm.cbSize    = sizeof(tpm);
    tpm.rcExclude = pnmrc->rc;
    MapWindowRect(_hwndRebar, HWND_DESKTOP, &tpm.rcExclude);
    TrackPopupMenuEx(hmenu, TPM_LEFTALIGN | TPM_VERTICAL, tpm.rcExclude.left, tpm.rcExclude.bottom,
                     _hwnd, &tpm);
    DestroyMenu(hmenu);
}

// Makes a band as high as the buttons of the toolbar in it
void CFrame::_UpdateBand(UINT id, HWND hwndTB)
{
    DWORD dwSize = (DWORD)SendMessage(hwndTB, TB_GETBUTTONSIZE, 0, 0);

    REBARBANDINFO rbbi = { 0 };
    rbbi.cbSize     = sizeof(rbbi);
    rbbi.fMask      = RBBIM_CHILDSIZE;
    rbbi.cyMinChild = HIWORD(dwSize);

    WPARAM iBand = SendMessage(_hwndRebar, RB_IDTOINDEX, id, 0);
    SendMessage(_hwndRebar, RB_SETBANDINFO, iBand, (LPARAM)&rbbi);
}

// The buttons for the views, with the size of the icons that the user likes.  They are
// tabs if the skin has some.
void CFrame::_UpdatePlaces()
{
    SendMessage(_hwndPlaces, TB_SETIMAGELIST, 0,
                (LPARAM)(UserOption_Read(SZ_OPTCOMPACT, FALSE) ? g_himlSmall : g_himlLarge));

    // It only makes the buttons higher by itself, never the other way around
    BOOL fTabs = g_skin.HasGroup(SKG_TABS);
    SendMessage(_hwndPlaces, TB_SETBUTTONSIZE, 0, 0);
    SendMessage(_hwndPlaces, TB_SETINDENT, fTabs ? g_skin.GetTabsLeft() : 0, 0);
    _SetButtons(_hwndPlaces, c_rgtdPlaces, ARRAYSIZE(c_rgtdPlaces));
    if (fTabs)
    {
        SendMessage(_hwndPlaces, TB_SETBUTTONSIZE, 0,
                    MAKELPARAM(LOWORD(SendMessage(_hwndPlaces, TB_GETBUTTONSIZE, 0, 0)), g_skin.GetTabHeight()));

        // That has changed the widths too
        for (int i = 0; i < ARRAYSIZE(c_rgtdPlaces); i++)
        {
            _SetButtonText(_hwndPlaces, c_rgtdPlaces[i].idCmd, c_rgtdPlaces[i].ids);
        }
    }
    if (_iView >= 0)
    {
        SendMessage(_hwndPlaces, TB_CHECKBUTTON, IDM_VIEW_NEWS + _iView, TRUE);
    }
    _UpdateBand(BAND_PLACES, _hwndPlaces);
}

BOOL CFrame::_CreateBars()
{
    //
    // The rebar only draws the edges between the bands.  We do the one below
    // it in _OnPaint.
    //
    _hwndRebar = CreateControl(REBARCLASSNAME,
                               WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS |
                               RBS_VARHEIGHT | RBS_BANDBORDERS |
                               CCS_NODIVIDER | CCS_NOPARENTALIGN,
                               WS_EX_CONTROLPARENT | WS_EX_COMPOSITED, _hwnd, IDC_REBAR);
    _hwndPlaces = _CreateToolbar(IDC_PLACES, g_himlLarge);
    _hwndTools = _CreateToolbar(IDC_TOOLS, g_himlSmall);
    _hwndQuickSearch = CreateControl(WC_EDIT, WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                     WS_EX_CLIENTEDGE, _hwnd, IDC_QUICKSEARCH);
    if (!_hwndRebar || !_hwndPlaces || !_hwndTools || !_hwndQuickSearch ||
        !_menubar.Create(_hwnd, IDR_MAINMENU, IDC_MENUBAR))
    {
        return FALSE;
    }

    TCHAR szText[80];
    LoadString(g_hinst, IDS_SEARCHFOR, szText, ARRAYSIZE(szText));

    _AddBand(-1, BAND_MENU, _menubar.GetWindow(), 0, NULL);
    _AddBand(-1, BAND_PLACES, _hwndPlaces, RBBS_BREAK | RBBS_USECHEVRON, NULL);
    _AddBand(-1, BAND_QUICKSEARCH, _hwndQuickSearch, 0, szText);
    _AddBand(-1, BAND_TOOLS, _hwndTools, RBBS_BREAK | RBBS_USECHEVRON, NULL);
    SetWindowSubclass(_hwndRebar, s_RebarProc, 0, (DWORD_PTR)this);

    _UpdateBand(BAND_MENU, _menubar.GetWindow());
    _UpdatePlaces();

    // The edit is as high as its text plus the border
    TEXTMETRIC tm = { 0 };
    HDC hdc = GetDC(_hwnd);
    if (hdc)
    {
        HFONT hfontOld = SelectFont(hdc, g_hfontUI);
        GetTextMetrics(hdc, &tm);
        SelectFont(hdc, hfontOld);
        ReleaseDC(_hwnd, hdc);
    }

    REBARBANDINFO rbbi = { 0 };
    rbbi.cbSize     = sizeof(rbbi);
    rbbi.fMask      = RBBIM_CHILDSIZE;
    rbbi.cxMinChild = ScaleX(CX_QUICKSEARCH);
    rbbi.cyMinChild = tm.tmHeight + ScaleX(8);
    WPARAM iBand = SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_QUICKSEARCH, 0);
    SendMessage(_hwndRebar, RB_SETBANDINFO, iBand, (LPARAM)&rbbi);

    return TRUE;
}

BOOL CFrame::_CreateStatusBar()
{
    _hwndStatus = CreateControl(STATUSCLASSNAME,
                                WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | SBARS_SIZEGRIP,
                                WS_EX_COMPOSITED, _hwnd, IDC_STATUSBAR);
    if (!_hwndStatus)
    {
        return FALSE;
    }

    _hwndProgress = CreateControl(PROGRESS_CLASS, 0, 0, _hwndStatus, 0);
    if (!_hwndProgress)
    {
        return FALSE;
    }

    SetWindowSubclass(_hwndStatus, s_StatusProc, 0, (DWORD_PTR)this);
    _SetStatusParts();
    _UpdateConnectionStatus();
    _UpdateUpdatesStatus(FALSE);
    _UpdateEngineStatus();
    _UpdateQueueStatus();
    return TRUE;
}

BOOL CFrame::_IsPartVisible(int iPart)
{
    switch (iPart)
    {
    case PART_UPDATES:
    case PART_QUEUE:
        return _rgszPart[iPart][0] != TEXT('\0');

    case PART_PROGRESS:
        return g_queue.GetStartedCount() > 0;

    default:
        return TRUE;
    }
}

//***   CFrame::_SetStatusParts
// NOTES
//  The status bar only knows the parts that are visible, so all of them have
//  another index when one of them comes or goes.  The last one in front of the
//  progress bar takes up the slack, that way the engine state stays visible when
//  the frame is small.
void CFrame::_SetStatusParts()
{
    // WARNING!  Must be in the same order as the PART_* values.  0 is for the ones
    // that take what is left.
    static const int c_rgcx[] = { CX_CONNECTIONPART, CX_VIEWPART, CX_UPDATESPART, 0, CX_PROGRESSPART, 0 };
    C_ASSERT(ARRAYSIZE(c_rgcx) == PART_MAX);

    RECT rc;
    GetClientRect(_hwndStatus, &rc);
    int cxEngine = (_iEngine == WHS_NOTINSTALLED) ? CX_NOWINDHAWKPART : CX_ENGINEPART;
    int xSlack = rc.right - ScaleX(cxEngine + (_IsPartVisible(PART_PROGRESS) ? CX_PROGRESSPART : 0));
    int iSlack = _IsPartVisible(PART_QUEUE) ? PART_QUEUE :
                 _IsPartVisible(PART_UPDATES) ? PART_UPDATES : PART_VIEW;

    int rgxRight[PART_MAX];
    int cParts = 0;
    int iProgress = -1;
    int x = 0;
    for (int i = 0; i < PART_MAX; i++)
    {
        if (_IsPartVisible(i))
        {
            x += ScaleX(c_rgcx[i]);
            if (i == iSlack)
            {
                x = max(x, xSlack);
            }

            // In a narrow window the last ones get cut off, but not the light
            x = min(x, max(rc.right - ScaleX(CX_ENGINEICONPART), 0));
            if (i == PART_PROGRESS)
            {
                iProgress = cParts;
            }
            rgxRight[cParts++] = (i == PART_ENGINE) ? -1 : x;
        }
    }
    SendMessage(_hwndStatus, SB_SETPARTS, cParts, (LPARAM)rgxRight);

    cParts = 0;
    for (int i = 0; i < PART_MAX; i++)
    {
        if (_IsPartVisible(i))
        {
            // n.b. _DrawUpdates has the text for this one
            BOOL fDraw = (i == PART_UPDATES);
            HICON hicon = _rgidIcon[i] ? _rghiconStatus[_rgidIcon[i] - IDI_FIRSTSTATUS] : NULL;
            SendMessage(_hwndStatus, SB_SETICON, cParts, (LPARAM)hicon);
            SendMessage(_hwndStatus, SB_SETTEXT, cParts | (fDraw ? SBT_OWNERDRAW : 0),
                        fDraw ? 0 : (LPARAM)_rgszPart[i]);
            cParts++;
        }
    }

    if (iProgress >= 0)
    {
        RECT rcPart;
        SendMessage(_hwndStatus, SB_GETRECT, iProgress, (LPARAM)&rcPart);
        InflateRect(&rcPart, -ScaleX(3), -ScaleX(2));
        SetWindowRect(_hwndProgress, &rcPart);
    }
}

// PART_UPDATES and PART_QUEUE go away if there is no text
void CFrame::_SetStatusText(int iPart, LPCTSTR pszText, UINT idIcon)
{
    if (StrCmp(_rgszPart[iPart], pszText) != 0 || _rgidIcon[iPart] != idIcon)
    {
        StrCpyN(_rgszPart[iPart], pszText, ARRAYSIZE(_rgszPart[iPart]));
        _rgidIcon[iPart] = idIcon;
        _SetStatusParts();
    }
}

// Updates are a red link.  Everything else that this part can say looks the same as
// in the other ones.
void CFrame::_DrawUpdates(const DRAWITEMSTRUCT *pdis)
{
    LPCTSTR pszText = _rgszPart[PART_UPDATES];
    HFONT hfont = GetWindowFont(_hwndStatus);
    HFONT hfontLink = NULL;
    LOGFONT lf;
    if (_fUpdates && GetObject(hfont, sizeof(lf), &lf))
    {
        lf.lfUnderline = TRUE;
        hfontLink = CreateFontIndirect(&lf);
    }

    HFONT hfontOld = SelectFont(pdis->hDC, hfontLink ? hfontLink : hfont);
    int iBkModeOld = SetBkMode(pdis->hDC, TRANSPARENT);
    COLORREF clrOld = SetTextColor(pdis->hDC,
                                   !_fUpdates ? g_skin.GetColor(SKC_STATUSTEXT) :
                                   g_skin.IsColorSet(SKC_STATUSLINK) ? g_skin.GetColor(SKC_STATUSLINK) :
                                                                       Util_GetAlertColor());

    // Only the text itself is the link, the part can be a lot wider
    SIZE siz = { 0 };
    GetTextExtentPoint32(pdis->hDC, pszText, lstrlen(pszText), &siz);
    _rcUpdates = pdis->rcItem;
    _rcUpdates.left += ScaleX(CX_STATUSTEXT);
    _rcUpdates.right = min(_rcUpdates.left + siz.cx, _rcUpdates.right);
    DrawText(pdis->hDC, pszText, -1, &_rcUpdates,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    SetTextColor(pdis->hDC, clrOld);
    SetBkMode(pdis->hDC, iBkModeOld);
    SelectFont(pdis->hDC, hfontOld);
    if (hfontLink)
    {
        DeleteFont(hfontLink);
    }
}

// returns:
//      the PART_* value if a click there does something, or -1
int CFrame::_HitTestStatus(POINT pt)
{
    // It shows help for a menu
    if (SendMessage(_hwndStatus, SB_ISSIMPLE, 0, 0))
    {
        return -1;
    }

    int cParts = 0;
    for (int i = 0; i < PART_MAX; i++)
    {
        RECT rc;
        if (_IsPartVisible(i) && SendMessage(_hwndStatus, SB_GETRECT, cParts++, (LPARAM)&rc) &&
            PtInRect(&rc, pt))
        {
            BOOL fHit = (i == PART_CONNECTION || i == PART_QUEUE ||
                         (i == PART_ENGINE && _iEngine == WHS_NOTINSTALLED) ||
                         (i == PART_UPDATES && _fUpdates && PtInRect(&_rcUpdates, pt)));
            return fHit ? i : -1;
        }
    }
    return -1;
}

void CFrame::_OnStatusClick(POINT pt)
{
    switch (_HitTestStatus(pt))
    {
    case PART_CONNECTION:
        _OnCommand(IDM_TOOLS_CHECKUPDATES);
        break;

    case PART_UPDATES:
        _ShowUpdates();
        break;

    case PART_QUEUE:
        _SetView(VIEW_QUEUE);
        break;

    case PART_ENGINE:
        _OfferWindhawk();
        break;

    default:
        break;
    }
}

void CFrame::_UpdateStatus()
{
    if (_iView >= 0)
    {
        TCHAR szText[128];
        _rgpView[_iView]->v_GetStatusText(szText, ARRAYSIZE(szText));
        _SetStatusText(PART_VIEW, szText);
    }
}

// There is no connection that stays open.  This is about the last download, and the
// list of mods is the one that somebody waits for.
void CFrame::_UpdateConnectionStatus()
{
    // WARNING!  Must be in the same order as the IDI_* values
    static const UINT c_rgids[] =
    {
        IDS_STATUS_NOTCONNECTED, IDS_STATUS_CONNECTING, IDS_STATUS_CONNECTED, IDS_STATUS_NOCONNECTION
    };
    C_ASSERT(ARRAYSIZE(c_rgids) == IDI_NOCONNECTION - IDI_NOTCONNECTED + 1);

    UINT idIcon = _viewSearch.IsLoadingCatalog() ? IDI_CONNECTING : _idConnection;
    TCHAR szText[80];
    LoadString(g_hinst, c_rgids[idIcon - IDI_NOTCONNECTED], szText, ARRAYSIZE(szText));
    _SetStatusText(PART_CONNECTION, szText, idIcon);
}

// Every answer starts the time until the next ping, so there are none as long as
// there is something to download.  There also are none before the first download, for
// the users who don't want us to go online by ourselves.
void CFrame::_OnConnection(BOOL fConnected)
{
    _idConnection = fConnected ? IDI_CONNECTED : IDI_NOCONNECTION;
    _fPingDue = FALSE;
    SetTimer(_hwnd, IDT_PING, fConnected ? PING_DELAY : PING_RETRYDELAY, NULL);
    _UpdateConnectionStatus();
}

// Not while nobody can see the answer
void CFrame::_Ping()
{
    KillTimer(_hwnd, IDT_PING);
    _fPingDue = !IsWindowVisible(_hwnd) || IsIconic(_hwnd);
    if (!_fPingDue && !Download_Ping())
    {
        SetTimer(_hwnd, IDT_PING, PING_DELAY, NULL);
    }
}

// returns:
//      how many updates there are, as far as we know
int CFrame::_GetUpdatesText(LPTSTR pszText, int cchText)
{
    UINT ids = IDS_STATUS_UPDATESUNKNOWN;
    int cUpdates = 0;
    if (_viewSearch.IsLoadingCatalog())
    {
        ids = IDS_STATUS_CHECKING;
    }
    else if (_viewSearch.IsCatalogReady())
    {
        cUpdates = _viewMods.GetUpdateCount();
        ids = (cUpdates > 1) ? IDS_STATUS_UPDATES :
              (cUpdates == 1) ? IDS_STATUS_ONEUPDATE : IDS_STATUS_NOUPDATES;
    }

    // n.b. only IDS_STATUS_UPDATES has something to format
    TCHAR szFormat[80];
    LoadString(g_hinst, ids, szFormat, ARRAYSIZE(szFormat));
    wnsprintf(pszText, cchText, szFormat, cUpdates);
    return cUpdates;
}

// fChecked is TRUE right after looking for updates.  The user may have asked for
// that, so there has to be an answer, but only for a while if it is that there is
// nothing to do.  While we are looking, PART_CONNECTION says so.
void CFrame::_UpdateUpdatesStatus(BOOL fChecked)
{
    TCHAR szText[80];
    _fUpdates = (_GetUpdatesText(szText, ARRAYSIZE(szText)) > 0);
    KillTimer(_hwnd, IDT_UPDATES);
    if (!_fUpdates)
    {
        if (fChecked)
        {
            SetTimer(_hwnd, IDT_UPDATES, UPDATES_DELAY, NULL);
        }
        else
        {
            szText[0] = TEXT('\0');
        }
    }
    _SetStatusText(PART_UPDATES, szText);
}

// Only updates are worth an alert.  Everything else is an answer for somebody who has
// used the menu of the icon, because nobody sees the status bar then.
void CFrame::_TellUpdates()
{
    TCHAR szText[80];
    if (_GetUpdatesText(szText, ARRAYSIZE(szText)) > 0 && Alert_IsEnabled())
    {
        LoadString(g_hinst, IDS_ALERT_UPDATES, szText, ARRAYSIZE(szText));
        _alert.Show(ALERT_UPDATES, szText);
    }
    else if (!IsWindowVisible(_hwnd) && !_fQuiet)
    {
        _tray.ShowTip(szText);
    }
    _fQuiet = FALSE;
}

void CFrame::_UpdateEngineStatus()
{
    // WARNING!  Must be in the same order as the WHS_* values
    static const UINT c_rgids[] =
    {
        IDS_STATUS_NOWINDHAWK, IDS_STATUS_ENGINESTOPPED, IDS_STATUS_ENGINE
    };
    TCHAR szText[80];
    _iEngine = Windhawk_GetStatus();
    LoadString(g_hinst, c_rgids[_iEngine], szText, ARRAYSIZE(szText));
    _SetStatusText(PART_ENGINE, szText, (_iEngine == WHS_RUNNING) ? IDI_READY : IDI_NOTREADY);
}

// Shows what the queue is doing right now
void CFrame::_UpdateQueueStatus()
{
    BOOL fStarted = (g_queue.GetStartedCount() > 0);
    TCHAR szText[160];
    szText[0] = TEXT('\0');

    if (fStarted)
    {
        const QUEUEITEM *pqi = g_queue.GetItem(0);

        TCHAR szFormat[80];
        LoadString(g_hinst, IDS_STATUS_INSTALLING, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, pqi->pmod->pszTitle);
        SendMessage(_hwndProgress, PBM_SETPOS, pqi->iPercent, 0);
    }
    else if (g_queue.GetCount() > 0)
    {
        LoadString(g_hinst, IDS_STATUS_QUEUEREADY, szText, ARRAYSIZE(szText));
    }

    // n.b. the progress bar comes and goes together with this text
    _SetStatusText(PART_QUEUE, szText);

    // The queue keeps going while the status bar shows help for a menu
    BOOL fHelp = (BOOL)SendMessage(_hwndStatus, SB_ISSIMPLE, 0, 0);
    ShowWindow(_hwndProgress, (fStarted && !fHelp) ? SW_SHOW : SW_HIDE);
}

void CFrame::_OnQueueChanged()
{
    _SetButtonText(_hwndPlaces, IDM_VIEW_QUEUE, IDS_QUEUECOUNT);
    _viewSearch.UpdateStates();
    _viewQueue.OnQueueChanged();
    _UpdateQueueStatus();
    _UpdateStatus();
    _UpdateButtons();

    // n.b. has to come last, this can finish an item and start the next one
    _installer.OnQueueChanged();
}

void CFrame::_OnQueueProgress()
{
    _viewQueue.OnQueueProgress();
    SendMessage(_hwndProgress, PBM_SETPOS, g_queue.GetItem(0)->iPercent, 0);
}

void CFrame::_OnQueueDone(int cWorked, int cFailed)
{
    if (!Alert_IsEnabled())
    {
        _TellUpdates();
        return;
    }

    // A single one goes by its name
    TCHAR szFormat[80];
    TCHAR szText[256];
    int cAll = cWorked + cFailed;
    const QUEUEITEM *pqi = (cAll == 1) ? g_queue.GetFinishedItem(g_queue.GetFinishedCount() - 1) : NULL;
    if (pqi)
    {
        LoadString(g_hinst, cFailed ? IDS_ALERT_FAILED : IDS_ALERT_DONE, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, pqi->pmod->pszTitle);
    }
    else if (cFailed > 0)
    {
        LoadString(g_hinst, IDS_ALERT_FAILEDMANY, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, cFailed, cAll);
    }
    else
    {
        LoadString(g_hinst, IDS_ALERT_DONEMANY, szFormat, ARRAYSIZE(szFormat));
        wnsprintf(szText, ARRAYSIZE(szText), szFormat, cAll);
    }
    _alert.Show(cFailed ? ALERT_FAILED : ALERT_DONE, szText);
}

// n.b. this is also for the catalog, that decides which mods have an update
void CFrame::_OnLibraryChanged()
{
    _viewMods.OnLibraryChanged();
    _viewSearch.UpdateStates();
    _UpdateUpdatesStatus(FALSE);

    // This may have been the very first mod
    if (!_fWatching)
    {
        _fWatching = Windhawk_Watch(_hwnd, FM_MODSCHANGED);
    }
    _UpdateStatus();
    _UpdateButtons();
}

// Whether somebody is counting on the mods to stay where they are.  That is
// everybody who has asked the user something about one of them.
BOOL CFrame::_IsBusy()
{
    GUITHREADINFO gti = { sizeof(gti) };
    return !IsWindowEnabled(_hwnd) ||
           (GetGUIThreadInfo(GetCurrentThreadId(), &gti) &&
            (gti.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE)));
}

// The icons in the title bar, on the taskbar and in the status bar
void CFrame::_UpdateIcons()
{
    static const int c_rgiMetric[] = { SM_CXSMICON, SM_CXICON };
    C_ASSERT(ICON_SMALL == 0 && ICON_BIG == 1);
    for (int i = 0; i < ARRAYSIZE(c_rgiMetric); i++)
    {
        HICON hicon;
        if (SUCCEEDED(Skin_LoadIcon(NULL, IDI_MAINAPP, GetSystemMetrics(c_rgiMetric[i]), &hicon)))
        {
            SendMessage(_hwnd, WM_SETICON, i, (LPARAM)hicon);
            if (_rghicon[i])
            {
                DestroyIcon(_rghicon[i]);
            }
            _rghicon[i] = hicon;
        }
    }

    // The status bar uses the old ones until it gets the others
    HICON rghiconOld[ARRAYSIZE(_rghiconStatus)];
    for (int i = 0; i < ARRAYSIZE(_rghiconStatus); i++)
    {
        HICON hicon;
        rghiconOld[i] = NULL;
        if (SUCCEEDED(Skin_LoadIcon(NULL, IDI_FIRSTSTATUS + i, GetSystemMetrics(SM_CXSMICON), &hicon)))
        {
            rghiconOld[i] = _rghiconStatus[i];
            _rghiconStatus[i] = hicon;
        }
    }
    if (_hwndStatus)
    {
        _SetStatusParts();
    }
    for (int i = 0; i < ARRAYSIZE(rghiconOld); i++)
    {
        if (rghiconOld[i])
        {
            DestroyIcon(rghiconOld[i]);
        }
    }
}

void CFrame::_ShowOptions()
{
    Options_Show(_hwnd);
    SetTimer(_hwnd, IDT_ENGINE, ENGINE_DELAY, NULL);
}

// For our own options, the dialog may still be open
void CFrame::_ApplyOptions()
{
    _tray.Update();

    // Also if it is still the same skin, somebody may be working on its files
    if (Util_LoadSkin())
    {
        _UpdateIcons();
        _tray.UpdateIcon();
        _UpdateSkin();
    }
    _ApplyViewOptions();
}

// The ones that are in the View menu too
void CFrame::_ApplyViewOptions()
{
    BOOL fHideMenu = (UserOption_Read(SZ_OPTHIDEMENU, FALSE) != 0);
    if (fHideMenu != _fHideMenu)
    {
        _fHideMenu = fHideMenu;
        _UpdateMenuBar();
        _Layout();
    }

    BOOL fHideAd = UserOption_Read(SZ_OPTHIDEAD, FALSE);
    for (int i = 0; i < VIEW_MAX; i++)
    {
        _rgpView[i]->ShowPane(SP_AD, !fHideAd);
    }

    BOOL fCompact = ((HIMAGELIST)SendMessage(_hwndPlaces, TB_GETIMAGELIST, 0, 0) == g_himlSmall);
    if ((UserOption_Read(SZ_OPTCOMPACT, FALSE) != 0) != fCompact)
    {
        _UpdatePlaces();
        _Layout();
    }
}

void CFrame::_ToggleViewOption(LPCTSTR pszName)
{
    LONG lRet = UserOption_Write(pszName, !UserOption_Read(pszName, FALSE));
    if (lRet == ERROR_SUCCESS)
    {
        _ApplyViewOptions();
    }
    else
    {
        ShowSaveError(_hwnd, lRet);
    }
}

//****************************************************************************
//
//  Icon in the notification area
//

void CFrame::_ShowFrame()
{
    if (!_fShown)
    {
        _ShowFirst(_nFirstShow);
    }
    else
    {
        ShowWindow(_hwnd, IsIconic(_hwnd) ? SW_RESTORE : SW_SHOW);
    }

    // There may be a dialog in front of it
    SetForegroundWindow(GetLastActivePopup(_hwnd));
    PostMessage(_hwnd, FM_OFFERUPDATE, 0, 0);
}

void CFrame::_ShowUpdates()
{
    _SetView(VIEW_MODS);
    _viewMods.ShowUpdates();
}

// Goes to where the user can do something about it
void CFrame::_OnAlertClicked(int iAlert)
{
    _ShowFrame();
    if (!IsWindowEnabled(_hwnd))
    {
        return;     // finish with the dialog first
    }

    if (iAlert == ALERT_UPDATES)
    {
        _ShowUpdates();
    }
    else
    {
        _SetView(VIEW_QUEUE);
    }
}

void CFrame::_OnTray(UINT uMsg)
{
    switch (uMsg)
    {
    case WM_LBUTTONDBLCLK:
    case NIN_KEYSELECT:
    case NIN_BALLOONUSERCLICK:
        _ShowFrame();
        break;

    case WM_CONTEXTMENU:
        if (!IsWindowEnabled(_hwnd))
        {
            // Finish with the dialog first
            _ShowFrame();
        }
        else
        {
            // The menu doesn't go away by itself if we are not in front, and the
            // next one doesn't open without the message afterwards
            POINT pt;
            GetCursorPos(&pt);
            SetForegroundWindow(_hwnd);
            HMENU hmenu = LoadMenu(g_hinst, MAKEINTRESOURCE(IDR_TRAYMENU));
            SetMenuDefaultItem(GetSubMenu(hmenu, 0), IDM_TRAY_OPEN, FALSE);
            ShowContextMenu(_hwnd, hmenu, pt);
            PostMessage(_hwnd, WM_NULL, 0, 0);
        }
        break;

    default:
        break;
    }
}

//****************************************************************************
//
//  Views
//

BOOL CFrame::_OnCreate()
{
    Download_SetNotify(_hwnd, FM_CONNECTION);
    _UpdateIcons();
    if (!_CreateBars() || !_CreateStatusBar() || !_installer.Create(_hwnd))
    {
        return FALSE;
    }

    for (int i = 0; i < VIEW_MAX; i++)
    {
        if (!_rgpView[i]->Create(_hwnd))
        {
            return FALSE;
        }
    }

    // The views have already picked up what is in there
    g_library.SetNotify(_hwnd);
    g_queue.SetNotify(_hwnd);

    _fHideMenu = (UserOption_Read(SZ_OPTHIDEMENU, FALSE) != 0);
    _LoadPanes();
    _UpdateSkin();

    int iView = UserOption_Read(SZ_OPTSTARTVIEW, VIEW_NEWS);
    _SetView((iView >= 0 && iView < VIEW_MAX) ? iView : VIEW_NEWS);
    _tray.Create(_hwnd, FM_TRAY);
    _alert.Initialize(_hwnd);

    // Something may have changed between loading the mods and this
    _fWatching = Windhawk_Watch(_hwnd, FM_MODSCHANGED);
    SetTimer(_hwnd, IDT_MODS, MODS_DELAY, NULL);

    // n.b. the option is the other way around, and doesn't have to be there
    int iNoUpdates = 0;
    Windhawk_ReadOption(WHO_APP, TEXT("DisableUpdateCheck"), &iNoUpdates);
    if (!iNoUpdates && Windhawk_GetStatus() != WHS_NOTINSTALLED)
    {
        PostMessage(_hwnd, WM_COMMAND, IDM_TOOLS_CHECKUPDATES, 0);
    }
    _CheckAppUpdate();
    return TRUE;
}

//  --------------------------------------------------------------------------
//  CFrame::_SetView
//
//  Arguments:  iView   =   VIEW_* value of the view to switch to.
//
//  Returns:    <none>
//
//  Purpose:    Shows a view and changes the toolbars and the status bar to
//              go with it.  The new view is shown before the old one is
//              hidden, so that the frame never shows through.
//
//  History:    2026-12-31  kfh         created
//  --------------------------------------------------------------------------

void CFrame::_SetView(int iView)
{
    ASSERT(iView >= 0 && iView < VIEW_MAX);

    if (iView != _iView)
    {
        int iViewOld = _iView;
        _iView = iView;

        TCHAR szFormat[40];
        TCHAR szView[40];
        TCHAR szTitle[80];
        LoadString(g_hinst, IDS_TITLEFORMAT, szFormat, ARRAYSIZE(szFormat));
        LoadString(g_hinst, c_rgViewTools[iView].idsTitle, szView, ARRAYSIZE(szView));
        wnsprintf(szTitle, ARRAYSIZE(szTitle), szFormat, szView);
        SetWindowText(_hwnd, szTitle);

        SendMessage(_hwndPlaces, TB_CHECKBUTTON, IDM_VIEW_NEWS + iView, TRUE);
        _SetButtons(_hwndTools, c_rgViewTools[iView].ptd, c_rgViewTools[iView].ctd);
        _UpdateBand(BAND_TOOLS, _hwndTools);
        _UpdateButtons();

        // My TweAzA only searches in itself, all others go to the Search view
        WPARAM iBand = SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_QUICKSEARCH, 0);
        TCHAR szLabel[80];
        LoadString(g_hinst, (iView == VIEW_MODS) ? IDS_SEARCHMYMODS : IDS_SEARCHFOR,
                   szLabel, ARRAYSIZE(szLabel));
        REBARBANDINFO rbbi = { 0 };
        rbbi.cbSize = sizeof(rbbi);
        rbbi.fMask  = RBBIM_TEXT;
        rbbi.lpText = szLabel;
        SendMessage(_hwndRebar, RB_SETBANDINFO, iBand, (LPARAM)&rbbi);
        if (iView != VIEW_MODS && (iViewOld == VIEW_MODS || iViewOld == VIEW_SEARCH))
        {
            // n.b. My TweAzA would take this for a new search, it gets its own text below
            SetWindowText(_hwndQuickSearch, TEXT(""));
        }
        _UpdateQuickSearch();

        _Layout();
        SetWindowPos(_rgpView[iView]->GetWindow(), HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        _rgpView[iView]->v_SetFocus();
        if (iViewOld >= 0)
        {
            ShowWindow(_rgpView[iViewOld]->GetWindow(), SW_HIDE);
        }

        _UpdateStatus();
    }
}

// The strip below the rebar for its etched edge
void CFrame::_GetEdgeRect(RECT *prc)
{
    RECT rcRebar;
    GetWindowRect(_hwndRebar, &rcRebar);

    _GetInnerRect(prc);
    prc->top += rcRebar.bottom - rcRebar.top;
    prc->bottom = prc->top + GetSystemMetrics(SM_CYEDGE);
}

void CFrame::_OnPaint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(_hwnd, &ps);
    if (hdc)
    {
        RECT rcEdge;
        _GetEdgeRect(&rcEdge);
        if (_fFramed)
        {
            _DrawFrame(hdc, &ps.rcPaint);
            FillRect(hdc, &rcEdge, g_skin.GetBrush(SKC_PANE));
        }
        if (!g_skin.HasBars())
        {
            DrawEdge(hdc, &rcEdge, EDGE_ETCHED, BF_TOP);
        }
        EndPaint(_hwnd, &ps);
    }
}

// The buttons for the views are more important than the search box next to them.  It gets
// smaller if there is not enough room for both, and then it goes away.  But nobody should
// lose what he is typing, or wonder where the other mods are.
//
// The Search view has its own box, so this is only for when the user can't see that one.
void CFrame::_SizeQuickSearch()
{
    RECT rc;
    _GetInnerRect(&rc);
    _UpdateQuickSearch();
    WPARAM iBand = SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_QUICKSEARCH, 0);
    REBARBANDINFO rbbi = { 0 };
    rbbi.cbSize = sizeof(rbbi);
    rbbi.fMask  = RBBIM_HEADERSIZE | RBBIM_CHILDSIZE | RBBIM_STYLE;
    SendMessage(_hwndRebar, RB_GETBANDINFO, iBand, (LPARAM)&rbbi);

    int cx = rc.right - rc.left - _GetToolbarWidth(_hwndPlaces) - rbbi.cxHeader - ScaleX(CX_BANDBORDERS);
    BOOL fHidden = (rbbi.fStyle & RBBS_HIDDEN) != 0;
    BOOL fHide = (_iView == VIEW_SEARCH && _viewSearch.IsPaneShown(SP_SIDE)) ||
                 (cx < ScaleX(CX_QUICKSEARCHMIN) && GetFocus() != _hwndQuickSearch &&
                  GetWindowTextLength(_hwndQuickSearch) == 0);

    UINT cxMin = min(max(cx, ScaleX(CX_QUICKSEARCHMIN)), ScaleX(CX_QUICKSEARCH));
    if (rbbi.cxMinChild != cxMin)
    {
        rbbi.fMask      = RBBIM_CHILDSIZE;
        rbbi.cxMinChild = cxMin;
        SendMessage(_hwndRebar, RB_SETBANDINFO, iBand, (LPARAM)&rbbi);
    }
    if (fHide != fHidden)
    {
        // n.b. the system takes the focus away from a window that gets hidden
        BOOL fFocus = (GetFocus() == _hwndQuickSearch);
        SendMessage(_hwndRebar, RB_SHOWBAND, iBand, !fHide);
        if (fHide && fFocus)
        {
            _rgpView[_iView]->v_SetFocus();
        }
    }

    // This leaves the smallest size for the search box, on the right.
    // n.b. RBBS_FIXEDSIZE would do that too, but the rebar moves such a band to
    // the first row, next to the menu bar.
    SendMessage(_hwndRebar, RB_MAXIMIZEBAND,
                SendMessage(_hwndRebar, RB_IDTOINDEX, BAND_PLACES, 0), FALSE);
}

void CFrame::_Layout()
{
    if (_iView < 0)
    {
        return;     // still in WM_CREATE
    }

    RECT rc;
    _GetInnerRect(&rc);
    _PositionMenuBar();
    _UpdateOverflow();

    // The rebar picks its own height for the width that we give it
    RECT rcEdge;
    _GetEdgeRect(&rcEdge);
    SetWindowPos(_hwndRebar, NULL, rc.left, rc.top, rc.right - rc.left, rcEdge.top - rc.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);

    _SizeQuickSearch();

    // The edge below the rebar only has to move if the height has changed
    int yEdgeOld = rcEdge.top;
    _GetEdgeRect(&rcEdge);
    if (rcEdge.top != yEdgeOld)
    {
        InvalidateRect(_hwnd, &rcEdge, TRUE);
    }
    rc.top = rcEdge.bottom;

    if (GetWindowStyle(_hwndStatus) & WS_VISIBLE)
    {
        RECT rcStatus;
        if (_IsStatusFixed())
        {
            rcStatus = rc;
            rcStatus.top = rc.bottom - _GetStatusHeight();
            SetWindowRect(_hwndStatus, &rcStatus);
        }
        GetWindowRect(_hwndStatus, &rcStatus);
        rc.bottom -= rcStatus.bottom - rcStatus.top;

        _SetStatusParts();
    }

    SetWindowRect(_rgpView[_iView]->GetWindow(), &rc);

    // There may be room for the form in the Search view now, or not anymore
    _SizeQuickSearch();
}

// returns:
//      name of the option, or NULL if there is nothing to remember about the pane
LPCTSTR CFrame::s_GetPaneOption(int iView, int iPane)
{
    return (iPane == SP_SIDE) ? c_rgViewTools[iView].pszHideLeft :
           (iPane == SP_INFO) ? c_rgViewTools[iView].pszHideInfo : NULL;
}

// The way that the user has left them the last time.  n.b. the views know about SP_AD
// by themselves.
void CFrame::_LoadPanes()
{
    for (int i = 0; i < VIEW_MAX; i++)
    {
        for (int iPane = 0; iPane < SP_MAX; iPane++)
        {
            LPCTSTR pszOption = s_GetPaneOption(i, iPane);
            if (pszOption && UserOption_Read(pszOption, FALSE))
            {
                _rgpView[i]->ShowPane(iPane, FALSE);
            }
        }
    }
    if (UserOption_Read(SZ_OPTHIDESTATUS, FALSE))
    {
        ShowWindow(_hwndStatus, SW_HIDE);
    }
}

// Only the user comes through here.  When Search opens More Info for a link in the news,
// that is not what he wants to have the next time.
void CFrame::_TogglePane(int iPane)
{
    CSplitView *pView = _rgpView[_iView];
    BOOL fShow = !pView->IsPaneVisible(iPane);
    pView->ShowPane(iPane, fShow);
    _SizeQuickSearch();
    _UpdateButtons();

    // Failure is nonfatal, the pane is just back the next time
    LPCTSTR pszOption = s_GetPaneOption(_iView, iPane);
    if (pszOption)
    {
        UserOption_Write(pszOption, !fShow);
    }
}

// The commands that move the panes.  They have another name in every view.
void CFrame::_UpdatePaneMenu(HMENU hmenu)
{
    static const struct
    {
        int     iPane;
        UINT    idCmd;
        int     cSides;
    } c_rgPanes[] =
    {
        { SP_SIDE, IDM_PANE_SIDE, PS_TOP },
        { SP_INFO, IDM_PANE_INFO, PS_MAX },
    };

    CSplitView *pView = _rgpView[_iView];
    for (int i = 0; i < ARRAYSIZE(c_rgPanes); i++)
    {
        int iPane = c_rgPanes[i].iPane;
        UINT idFirst = c_rgPanes[i].idCmd;
        TCHAR szPane[40];
        LoadString(g_hinst, (iPane == SP_INFO) ? ((_iView == VIEW_QUEUE) ? IDS_FINISHED : IDS_MOREINFO) :
                            (_iView == VIEW_SEARCH) ? IDS_SEARCHFIELD : IDS_FOLDERS,
                   szPane, ARRAYSIZE(szPane));
        for (int iSide = 0; iSide < c_rgPanes[i].cSides; iSide++)
        {
            TCHAR szFormat[40];
            TCHAR szText[80];
            LoadString(g_hinst, IDS_PANE_SIDELEFT + idFirst + iSide - IDM_PANE_SIDE, szFormat, ARRAYSIZE(szFormat));
            wnsprintf(szText, ARRAYSIZE(szText), szFormat, szPane);

            MENUITEMINFO mii = { 0 };
            mii.cbSize     = sizeof(mii);
            mii.fMask      = MIIM_STRING | MIIM_STATE;
            mii.fState     = pView->IsPaneVisible(iPane) ? MFS_ENABLED : MFS_GRAYED;
            mii.dwTypeData = szText;
            SetMenuItemInfo(hmenu, idFirst + iSide, FALSE, &mii);
        }
        if (pView->HasPane(iPane))
        {
            CheckMenuRadioItem(hmenu, idFirst, idFirst + c_rgPanes[i].cSides - 1,
                               idFirst + pView->GetPaneSide(iPane), MF_BYCOMMAND);
        }
    }
}

void CFrame::_ToggleStatusBar()
{
    BOOL fShow = !(GetWindowStyle(_hwndStatus) & WS_VISIBLE);
    ShowWindow(_hwndStatus, fShow ? SW_SHOW : SW_HIDE);
    _Layout();

    // Ditto
    UserOption_Write(SZ_OPTHIDESTATUS, !fShow);
}

void CFrame::_UpdateButtons()
{
    if (_iView < 0)
    {
        return;     // still in WM_CREATE
    }

    CSplitView *pView = _rgpView[_iView];

    // These fail harmlessly if the current toolbar doesn't have the button
    SendMessage(_hwndTools, TB_CHECKBUTTON, IDM_VIEW_LEFTPANE, pView->IsPaneVisible(SP_SIDE));
    SendMessage(_hwndTools, TB_CHECKBUTTON, IDM_VIEW_MOREINFO, pView->IsPaneVisible(SP_INFO));
    SendMessage(_hwndTools, TB_ENABLEBUTTON, IDM_QUEUE_START, g_queue.CanStart());
    SendMessage(_hwndTools, TB_ENABLEBUTTON, IDM_QUEUE_STOP, g_queue.GetStartedCount() > 0);
    SendMessage(_hwndTools, TB_ENABLEBUTTON, IDM_TOOLS_UPDATEALL, _viewMods.GetUpdateCount() > 0);

    for (int i = 0; i < ARRAYSIZE(c_rgidViewCommands); i++)
    {
        SendMessage(_hwndTools, TB_ENABLEBUTTON, c_rgidViewCommands[i],
                    pView->v_IsCommandEnabled(c_rgidViewCommands[i]));
    }

    // A mod can either be edited or forked, so there is only one of these at a
    // time.  Most of the time there is nothing to compile.
    if (_iView == VIEW_MODS)
    {
        BOOL fFork = pView->v_IsCommandEnabled(IDM_MOD_FORK);
        SendMessage(_hwndTools, TB_HIDEBUTTON, IDM_MOD_EDIT, fFork);
        SendMessage(_hwndTools, TB_HIDEBUTTON, IDM_MOD_FORK, !fFork);
        SendMessage(_hwndTools, TB_HIDEBUTTON, IDM_MOD_COMPILE, !pView->v_IsCommandEnabled(IDM_MOD_COMPILE));
    }
    _UpdateOverflow();
}

// My TweAzA remembers what the user has searched for, and can also be the one that
// ends the search
void CFrame::_UpdateQuickSearch()
{
    TCHAR szText[256];
    GetWindowText(_hwndQuickSearch, szText, ARRAYSIZE(szText));
    if (_iView == VIEW_MODS && StrCmp(szText, _viewMods.GetSearchText()) != 0)
    {
        SetWindowText(_hwndQuickSearch, _viewMods.GetSearchText());
    }
    else if (_iView == VIEW_SEARCH && GetFocus() != _hwndQuickSearch)
    {
        // Same as in the form, see _SizeQuickSearch.  The list doesn't follow every key
        // here, so leave it alone while somebody is typing.
        TCHAR szForm[256];
        _viewSearch.GetSearchText(szForm, ARRAYSIZE(szForm));
        if (StrCmp(szText, szForm) != 0)
        {
            SetWindowText(_hwndQuickSearch, szForm);
        }
    }
}

void CFrame::_QuickSearch()
{
    if (_iView == VIEW_MODS)
    {
        // The list has been following every key already
        _viewMods.v_SetFocus();
        return;
    }

    TCHAR szText[256];
    GetWindowText(_hwndQuickSearch, szText, ARRAYSIZE(szText));
    _viewSearch.SetSearchText(szText);
    _SetView(VIEW_SEARCH);
    _viewSearch.v_OnCommand(IDM_SEARCH_NOW);
}

//****************************************************************************
//
//  Messages
//

void CFrame::_OnCommand(UINT idCmd)
{
    switch (idCmd)
    {
    case IDOK:
        // IsDialogMessage sends this when the user hits ENTER in any edit
        if (GetFocus() == _hwndQuickSearch)
        {
            _QuickSearch();
        }
        else if (_iView == VIEW_SEARCH && _viewSearch.IsSearchText(GetFocus()))
        {
            _viewSearch.v_OnCommand(IDM_SEARCH_NOW);
        }
        break;

    case IDM_FILE_NEWMOD:
        Editor_NewMod(_hwnd);
        break;

    case IDM_FILE_INSTALL:
        {
            CFilesDialog dlg;
            if (dlg.Show(_hwnd))
            {
                _SetView(VIEW_QUEUE);
            }
        }
        break;

    case IDM_FILE_NEWSEARCH:
        if (_iView == VIEW_MODS)
        {
            SetWindowText(_hwndQuickSearch, TEXT(""));
            SetFocus(_hwndQuickSearch);
            break;
        }
        _viewSearch.SetSearchText(TEXT(""));
        _SetView(VIEW_SEARCH);
        if (_viewSearch.IsPaneShown(SP_SIDE))
        {
            _viewSearch.v_SetFocus();
        }
        else
        {
            SetWindowText(_hwndQuickSearch, TEXT(""));
            SetFocus(_hwndQuickSearch);
        }
        break;

    case IDM_FILE_CLOSE:
        SendMessage(_hwnd, WM_CLOSE, 0, 0);
        break;

    case IDM_FILE_EXIT:
        DestroyWindow(_hwnd);
        break;

    case IDM_TRAY_OPEN:
        _ShowFrame();
        break;

    case IDM_VIEW_NEWS:
    case IDM_VIEW_MODS:
    case IDM_VIEW_SEARCH:
    case IDM_VIEW_QUEUE:
        _SetView(idCmd - IDM_VIEW_NEWS);
        break;

    case IDM_VIEW_LEFTPANE:
        _TogglePane(SP_SIDE);
        break;

    case IDM_VIEW_MOREINFO:
        _TogglePane(SP_INFO);
        break;

    case IDM_PANE_SIDE + PS_LEFT:
    case IDM_PANE_SIDE + PS_RIGHT:
        _rgpView[_iView]->MovePane(SP_SIDE, idCmd - IDM_PANE_SIDE);
        break;

    case IDM_PANE_INFO + PS_LEFT:
    case IDM_PANE_INFO + PS_RIGHT:
    case IDM_PANE_INFO + PS_TOP:
    case IDM_PANE_INFO + PS_BOTTOM:
        _rgpView[_iView]->MovePane(SP_INFO, idCmd - IDM_PANE_INFO);
        break;

    case IDM_VIEW_COLUMNS:
        if (_rgpView[_iView]->v_GetList())
        {
            ListColumns_Choose(_rgpView[_iView]->v_GetList());
        }
        break;

    case IDM_VIEW_ADVERT:
        _ToggleViewOption(SZ_OPTHIDEAD);
        break;

    case IDM_VIEW_MENUBAR:
        _ToggleViewOption(SZ_OPTHIDEMENU);
        break;

    case IDM_VIEW_COMPACT:
        _ToggleViewOption(SZ_OPTCOMPACT);
        break;

    case IDM_VIEW_STATUSBAR:
        _ToggleStatusBar();
        break;

    case IDM_PACK_NEW:
    case IDM_PACK_IMPORT:
        _SetView(VIEW_MODS);
        _viewMods.v_OnCommand(idCmd);
        break;

    case IDM_QUEUE_START:
        g_queue.Start();
        break;

    case IDM_QUEUE_STOP:
        g_queue.Stop();
        break;

    case IDM_TOOLS_CHECKUPDATES:
        _viewSearch.LoadCatalog();
        break;

    case IDM_TOOLS_UPDATEALL:
        _viewMods.UpdateAll();
        break;

    case IDM_TOOLS_OPTIONS:
        _ShowOptions();
        break;

    case IDM_HELP_DISCUSS:
        ShellExecute(_hwnd, NULL, c_szDiscussUrl, NULL, NULL, SW_SHOWNORMAL);
        break;

    case IDM_HELP_UPDATE:
        _ShowAppUpdate(NULL);
        break;

    case IDM_HELP_ABOUT:
        About_Show(_hwnd);
        break;

    default:
        // The views count on having a selection for these.  A grayed item is
        // not enough, WM_COMMAND doesn't have to come from the menu.
        if (idCmd >= IDM_FIRST && idCmd <= IDM_LAST &&
            (!IsViewCommand(idCmd) || _rgpView[_iView]->v_IsCommandEnabled(idCmd)))
        {
            _rgpView[_iView]->v_OnCommand(idCmd);
        }
        break;
    }
}

LRESULT CFrame::_OnNotify(LPNMHDR pnmh)
{
    switch (pnmh->code)
    {
    case TTN_GETDISPINFO:
        {
            LPNMTTDISPINFO pttdi = (LPNMTTDISPINFO)pnmh;
            pttdi->lpszText = MAKEINTRESOURCE(pttdi->hdr.idFrom);
            pttdi->hinst    = g_hinst;
        }
        break;

    case NM_CUSTOMDRAW:
        if (pnmh->hwndFrom == _hwndRebar)
        {
            return _DrawBand((const NMCUSTOMDRAW *)pnmh);
        }
        if (pnmh->hwndFrom == _hwndPlaces || pnmh->hwndFrom == _hwndTools)
        {
            return _DrawToolbar((LPNMTBCUSTOMDRAW)pnmh);
        }
        if (pnmh->hwndFrom == _menubar.GetWindow())
        {
            LPNMTBCUSTOMDRAW ptbcd = (LPNMTBCUSTOMDRAW)pnmh;
            if (ptbcd->nmcd.dwDrawStage == CDDS_PREPAINT)
            {
                _DrawBarBackground(pnmh->hwndFrom, ptbcd->nmcd.hdc);
            }
            return _menubar.OnCustomDraw(ptbcd);
        }
        break;

    case NM_CLICK:
        if (pnmh->hwndFrom == _hwndStatus)
        {
            _OnStatusClick(((LPNMMOUSE)pnmh)->pt);
        }
        break;

    case TBN_DROPDOWN:
        // Only the menu bar has buttons that do this
        _menubar.OnDropDown(((LPNMTOOLBAR)pnmh)->iItem);
        return TBDDRET_DEFAULT;

    case RBN_HEIGHTCHANGE:
        _Layout();
        break;

    case RBN_CHEVRONPUSHED:
        _ShowOverflow((const NMREBARCHEVRON *)pnmh);
        break;

    case RBN_CHILDSIZE:
        {
            // The rebar would run the edit right into the edge of the window
            LPNMREBARCHILDSIZE pnmrc = (LPNMREBARCHILDSIZE)pnmh;
            if (pnmrc->wID == BAND_QUICKSEARCH)
            {
                pnmrc->rcChild.right -= ScaleX(CX_QUICKSEARCHGAP);
            }
        }
        break;

    default:
        break;
    }
    return 0;
}

void CFrame::_OnInitMenuPopup(HMENU hmenu)
{
    CSplitView *pView = _rgpView[_iView];

    // n.b. these do nothing for ids that are not in this popup
    _UpdatePaneMenu(hmenu);
    CheckMenuRadioItem(hmenu, IDM_VIEW_NEWS, IDM_VIEW_QUEUE, IDM_VIEW_NEWS + _iView, MF_BYCOMMAND);
    EnableMenuItem(hmenu, IDM_VIEW_COLUMNS, pView->v_GetList() ? MF_ENABLED : MF_GRAYED);

    // News and Queue don't have a side pane, and the finished items of the last one
    // can't be closed
    BOOL fHasPanes = pView->HasPane(SP_SIDE);
    TCHAR szText[80];
    LoadString(g_hinst, (_iView == VIEW_SEARCH) ? IDS_SEARCHFIELD : IDS_FOLDERS,
               szText, ARRAYSIZE(szText));

    MENUITEMINFO mii = { 0 };
    mii.cbSize     = sizeof(mii);
    mii.fMask      = MIIM_STRING | MIIM_STATE;
    mii.fState     = (fHasPanes ? MFS_ENABLED : MFS_GRAYED) |
                     (pView->IsPaneVisible(SP_SIDE) ? MFS_CHECKED : MFS_UNCHECKED);
    mii.dwTypeData = szText;
    SetMenuItemInfo(hmenu, IDM_VIEW_LEFTPANE, FALSE, &mii);

    mii.fMask  = MIIM_STATE;
    mii.fState = (fHasPanes ? MFS_ENABLED : MFS_GRAYED) |
                 ((fHasPanes && pView->IsPaneVisible(SP_INFO)) ? MFS_CHECKED : MFS_UNCHECKED);
    SetMenuItemInfo(hmenu, IDM_VIEW_MOREINFO, FALSE, &mii);

    CheckMenuItem(hmenu, IDM_MOD_HOLD,
                  (_iView == VIEW_MODS && _viewMods.IsModHeld()) ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(hmenu, IDM_VIEW_STATUSBAR,
                  (GetWindowStyle(_hwndStatus) & WS_VISIBLE) ? MF_CHECKED : MF_UNCHECKED);
    CheckMenuItem(hmenu, IDM_VIEW_MENUBAR, _fHideMenu ? MF_UNCHECKED : MF_CHECKED);
    CheckMenuItem(hmenu, IDM_VIEW_COMPACT,
                  UserOption_Read(SZ_OPTCOMPACT, FALSE) ? MF_CHECKED : MF_UNCHECKED);

    // It is below the folders or the search form, and News and Queue don't have those
    CheckMenuItem(hmenu, IDM_VIEW_ADVERT,
                  (fHasPanes && !UserOption_Read(SZ_OPTHIDEAD, FALSE)) ? MF_CHECKED : MF_UNCHECKED);
    EnableMenuItem(hmenu, IDM_VIEW_ADVERT, fHasPanes ? MF_ENABLED : MF_GRAYED);

    EnableMenuItem(hmenu, IDM_QUEUE_START, g_queue.CanStart() ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(hmenu, IDM_QUEUE_STOP,
                   (g_queue.GetStartedCount() > 0) ? MF_ENABLED : MF_GRAYED);
    EnableMenuItem(hmenu, IDM_TOOLS_UPDATEALL,
                   (_viewMods.GetUpdateCount() > 0) ? MF_ENABLED : MF_GRAYED);

    for (int i = 0; i < ARRAYSIZE(c_rgidViewCommands); i++)
    {
        EnableMenuItem(hmenu, c_rgidViewCommands[i],
                       pView->v_IsCommandEnabled(c_rgidViewCommands[i]) ? MF_ENABLED : MF_GRAYED);
    }
}

void CFrame::_OnMenuSelect(UINT idCmd, UINT uFlags, HMENU hmenu)
{
    if (uFlags == 0xFFFF && !hmenu)
    {
        // The menu is gone
        SendMessage(_hwndStatus, SB_SIMPLE, FALSE, 0);
        _UpdateQueueStatus();
    }
    else
    {
        _szHelp[0] = TEXT('\0');
        if (!(uFlags & (MF_POPUP | MF_SEPARATOR | MF_SYSMENU)))
        {
            LoadString(g_hinst, idCmd, _szHelp, ARRAYSIZE(_szHelp));
        }

        ShowWindow(_hwndProgress, SW_HIDE);
        SendMessage(_hwndStatus, SB_SIMPLE, TRUE, 0);
        SendMessage(_hwndStatus, SB_SETTEXT, SB_SIMPLEID | SBT_NOBORDERS, (LPARAM)_szHelp);
    }
}

//
// Used by _OnSettingChange to visit every window we own
//
typedef struct tagBROADCAST
{
    UINT    uMsg;
    WPARAM  wParam;
    LPARAM  lParam;
    HFONT   hfontOld;               // replace this font with g_hfontUI
} BROADCAST;

static BOOL CALLBACK _BroadcastProc(HWND hwnd, LPARAM lParam)
{
    const BROADCAST *pbc = (const BROADCAST *)lParam;

    if (pbc->hfontOld && GetWindowFont(hwnd) == pbc->hfontOld)
    {
        SetWindowFont(hwnd, g_hfontUI, TRUE);
    }
    SendMessage(hwnd, pbc->uMsg, pbc->wParam, pbc->lParam);
    return TRUE;
}

//***   CFrame::_OnSettingChange
// NOTES
//  WM_SETTINGCHANGE and WM_SYSCOLORCHANGE only go to top level windows.  The
//  common controls cache fonts and colors, so pass the message on to them.
void CFrame::_OnSettingChange(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    BROADCAST bc = { uMsg, wParam, lParam, NULL };

    // High contrast is a setting, so this is for both of the messages
    Util_UpdateColors();

    if (uMsg == WM_SETTINGCHANGE)
    {
        HFONT hfontNew = CreateUIFont(FALSE);
        if (hfontNew)
        {
            bc.hfontOld = g_hfontUI;
            g_hfontUI = hfontNew;
        }
    }

    EnumChildWindows(_hwnd, _BroadcastProc, (LPARAM)&bc);

    // n.b. this comes back here with WM_SYSCOLORCHANGE
    if (uMsg == WM_SETTINGCHANGE && wParam == SPI_SETHIGHCONTRAST && Skin_Load())
    {
        _UpdateSkin();
    }

    if (bc.hfontOld)
    {
        DeleteFont(bc.hfontOld);
        _menubar.UpdateFont();
        _UpdateTitleWidth();
        if (!_fFramed)
        {
            _UpdateBand(BAND_MENU, _menubar.GetWindow());
        }
        _UpdatePlaces();
        _UpdateBand(BAND_TOOLS, _hwndTools);
        _Layout();
    }
}

// So that the menu doesn't move when the user goes to another view
void CFrame::_UpdateTitleWidth()
{
    TCHAR szFormat[40];
    LoadString(g_hinst, IDS_TITLEFORMAT, szFormat, ARRAYSIZE(szFormat));
    _cxTitle = 0;

    HDC hdc = GetDC(_hwnd);
    if (hdc)
    {
        HFONT hfontOld = SelectFont(hdc, g_hfontUI);
        for (int i = 0; i < ARRAYSIZE(c_rgViewTools); i++)
        {
            TCHAR szView[40];
            TCHAR szTitle[80];
            SIZE siz = { 0 };
            LoadString(g_hinst, c_rgViewTools[i].idsTitle, szView, ARRAYSIZE(szView));
            wnsprintf(szTitle, ARRAYSIZE(szTitle), szFormat, szView);
            GetTextExtentPoint32(hdc, szTitle, lstrlen(szTitle), &siz);
            _cxTitle = max(_cxTitle, siz.cx);
        }
        SelectFont(hdc, hfontOld);
        ReleaseDC(_hwnd, hdc);
    }
}

LRESULT CFrame::v_WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    LRESULT lres;
    if (_fFramed && _OnFrameMessage(uMsg, wParam, lParam, &lres))
    {
        return lres;
    }

    switch (uMsg)
    {
    case WM_CREATE:
        return _OnCreate() ? 0 : -1;

    case WM_CLOSE:
        if (_tray.IsVisible())
        {
            ShowWindow(hwnd, SW_HIDE);
            _tray.ShowFirstTip();
            return 0;
        }
        break;

    case WM_ENDSESSION:
        // Nobody gets WM_DESTROY when the user logs off.  The lists have something to
        // save too.
        if (wParam)
        {
            BROADCAST bc = { uMsg, wParam, lParam, NULL };
            _SavePlacement();
            EnumChildWindows(hwnd, _BroadcastProc, (LPARAM)&bc);
        }
        return 0;

    case WM_DESTROY:
        _SavePlacement();
        _tray.Destroy();
        _alert.Destroy();
        for (int i = 0; i < ARRAYSIZE(_rghicon); i++)
        {
            SendMessage(hwnd, WM_SETICON, i, 0);
            if (_rghicon[i])
            {
                DestroyIcon(_rghicon[i]);
                _rghicon[i] = NULL;
            }
        }
        for (int i = 0; i < ARRAYSIZE(_rghiconStatus); i++)
        {
            if (_rghiconStatus[i])
            {
                DestroyIcon(_rghiconStatus[i]);
                _rghiconStatus[i] = NULL;
            }
        }
        LocalFree(_pszOpenFile);
        _pszOpenFile = NULL;
        PostQuitMessage(0);
        return 0;

    case WM_COPYDATA:
        {
            // n.b. don't count on the other side, this could be anybody
            const COPYDATASTRUCT *pcds = (const COPYDATASTRUCT *)lParam;
            LPCTSTR pszPath = (LPCTSTR)pcds->lpData;
            int cch = pcds->cbData / sizeof(TCHAR);
            if (pcds->dwData != FCD_OPENFILE || !pszPath || cch < 2 || cch > MAX_PATH ||
                pszPath[cch - 1] || PathIsRelative(pszPath))
            {
                return FALSE;
            }
            OpenFile(pszPath);
        }
        return TRUE;

    case FM_OPENFILE:
        _OpenNextFile();
        return 0;

    case FM_CHECKWINDHAWK:
        _CheckWindhawk();
        return 0;

    case FM_APPUPDATE:
        _OnAppUpdate((DOWNLOAD *)lParam);
        return 0;

    case FM_OFFERUPDATE:
        _OfferAppUpdate();
        return 0;

    case WM_ENABLE:
    case WM_EXITMENULOOP:
        if (_pszOpenFile)
        {
            PostMessage(hwnd, FM_OPENFILE, 0, 0);
        }
        if (_fOfferUpdate)
        {
            PostMessage(hwnd, FM_OFFERUPDATE, 0, 0);
        }
        break;

    case WM_TIMER:
        if (wParam == IDT_ENGINE)
        {
            KillTimer(hwnd, IDT_ENGINE);
            _UpdateEngineStatus();
        }
        else if (wParam == IDT_UPDATES)
        {
            _UpdateUpdatesStatus(FALSE);
        }
        else if (wParam == IDT_PING)
        {
            _Ping();
        }
        else if (wParam == IDT_APPUPDATE)
        {
            _CheckAppUpdate();
        }
        else if (wParam == IDT_MODS && !_IsBusy())
        {
            KillTimer(hwnd, IDT_MODS);
            g_library.ReloadChanged();
        }
        return 0;

    case FM_MODSCHANGED:
        _fWatching = Windhawk_Watch(hwnd, FM_MODSCHANGED);
        SetTimer(hwnd, IDT_MODS, MODS_DELAY, NULL);
        return 0;

    case FM_CONNECTION:
        _OnConnection((BOOL)wParam);
        return 0;

    case WM_DRAWITEM:
        if (((const DRAWITEMSTRUCT *)lParam)->hwndItem == _hwndStatus)
        {
            _DrawUpdates((const DRAWITEMSTRUCT *)lParam);
            return TRUE;
        }
        break;

    case WM_SETCURSOR:
        if ((HWND)wParam == _hwndStatus && LOWORD(lParam) == HTCLIENT)
        {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(_hwndStatus, &pt);
            if (_HitTestStatus(pt) >= 0)
            {
                SetCursor(LoadCursor(NULL, IDC_HAND));
                return TRUE;
            }
        }
        break;

    case FM_TRAY:
        _OnTray((UINT)lParam);
        return 0;

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED)
        {
            // The status bar positions itself, unless there is a skin
            SendMessage(_hwndStatus, WM_SIZE, 0, 0);
            _UpdateRegion();
            _Layout();
        }
        return 0;

    case WM_ERASEBKGND:
        return Util_EraseBackground(hwnd, (HDC)wParam);

    case WM_PAINT:
        _OnPaint();
        return 0;

    case WM_GETMINMAXINFO:
        ((LPMINMAXINFO)lParam)->ptMinTrackSize.x = ScaleX(CX_FRAMEMIN);
        ((LPMINMAXINFO)lParam)->ptMinTrackSize.y = ScaleX(CY_FRAMEMIN);
        return 0;

    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE)
        {
            _hwndFocus = GetFocus();
            _menubar.OnDeactivate();
        }
        else
        {
            if (_fPingDue)
            {
                _Ping();
            }
            if (_fOfferUpdate)
            {
                PostMessage(hwnd, FM_OFFERUPDATE, 0, 0);
            }
        }
        break;

    case WM_ACTIVATEAPP:
        // The user may have stopped or started it in the meantime
        if (wParam && _hwndStatus)
        {
            _UpdateEngineStatus();

            // Or saved something in an editor
            _viewMods.RefreshDrafts();
            _UpdateButtons();

            // Not possible as long as there is no mod, or no Windhawk
            if (!_fWatching && _iView >= 0)
            {
                _fWatching = Windhawk_Watch(hwnd, FM_MODSCHANGED);
                SetTimer(hwnd, IDT_MODS, MODS_DELAY, NULL);
            }
        }
        break;

    case WM_SYSCOMMAND:
        // The low four bits are used by the system
        if ((wParam & 0xFFF0) == SC_KEYMENU && !IsIconic(hwnd) &&
            _menubar.OnKeyMenu((TCHAR)lParam))
        {
            return 0;
        }
        break;

    case WM_SETFOCUS:
        if (_hwndFocus && IsChild(hwnd, _hwndFocus) && IsWindowVisible(_hwndFocus))
        {
            SetFocus(_hwndFocus);
        }
        else if (_iView >= 0)
        {
            _rgpView[_iView]->v_SetFocus();
        }
        return 0;

    case WM_COMMAND:
        if (lParam && (HWND)lParam == _hwndQuickSearch)
        {
            if (HIWORD(wParam) == EN_CHANGE && _iView == VIEW_MODS)
            {
                TCHAR szText[256];
                GetWindowText(_hwndQuickSearch, szText, ARRAYSIZE(szText));
                _viewMods.SetSearchText(szText);
            }
            else if (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS)
            {
                // In a narrow window it is only there while somebody uses it
                _SizeQuickSearch();
            }
            return 0;
        }
        _OnCommand(LOWORD(wParam));
        return 0;

    case WM_NOTIFY:
        return _OnNotify((LPNMHDR)lParam);

    case WM_INITMENUPOPUP:
        if (!HIWORD(lParam))        // not the system menu
        {
            _OnInitMenuPopup((HMENU)wParam);
        }
        return 0;

    case WM_MENUSELECT:
        _menubar.OnMenuSelect(HIWORD(wParam), (HMENU)lParam);
        _OnMenuSelect(LOWORD(wParam), HIWORD(wParam), (HMENU)lParam);
        return 0;

    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE:
        _OnSettingChange(uMsg, wParam, lParam);
        return 0;

    case WM_THEMECHANGED:
        _menubar.OnThemeChanged();
        break;

    case FM_MENUACTIVE:
        _fMenuActive = (BOOL)wParam;
        if (_fHideMenu)
        {
            _UpdateMenuBar();
            _Layout();
        }
        return 0;

    case FM_OPENMENU:
        _menubar.OpenMenu((int)wParam);
        return 0;

    case FM_UPDATESTATUS:
        _UpdateQuickSearch();
        _UpdateStatus();
        _UpdateButtons();
        return 0;

    case FM_QUEUECHANGED:
        _OnQueueChanged();
        return 0;

    case FM_QUEUEPROGRESS:
        _OnQueueProgress();
        return 0;

    case FM_QUEUEDONE:
        _OnQueueDone((int)wParam, (int)lParam);
        PostMessage(hwnd, FM_OFFERUPDATE, 0, 0);
        return 0;

    case FM_ALERTCLICKED:
        _OnAlertClicked((int)wParam);
        return 0;

    case FM_DRAFTINSTALLED:
        // It may be a new one, the next Edit or Compile is most likely about it
        _viewMods.SelectMod(((const MODINFO *)lParam)->pszId);
        if (!_IsBusy())
        {
            Editor_AskAboutOriginal(hwnd, (const MODINFO *)lParam);
        }
        return 0;

    case FM_APPLYOPTIONS:
        _ApplyOptions();
        return 0;

    case FM_SHOWMOD:
        _SetView(VIEW_SEARCH);
        _viewSearch.ShowMod((LPCTSTR)lParam, (BOOL)wParam);
        LocalFree((HLOCAL)lParam);
        return 0;

    case FM_SHOWDRAFT:
        _SetView(VIEW_MODS);
        _viewMods.ShowDraft((LPCTSTR)lParam);
        return 0;

    case FM_DRAFTFAILED:
        // n.b. the Queue has it too, if this is not a good time
        for (int i = g_queue.GetFinishedCount() - 1; i >= 0 && !_IsBusy(); i--)
        {
            if ((LPARAM)g_queue.GetFinishedItem(i)->pmod == lParam)
            {
                ShowQueueDetails(hwnd, g_queue.GetFinishedItem(i));
                break;
            }
        }
        return 0;

    case FM_SAVEFAILED:
        if (lParam)
        {
            ShowError(hwnd, IDS_PACKSNOTSAVED, (LONG)wParam);
        }
        else
        {
            ShowSaveError(hwnd, (LONG)wParam);
        }
        return 0;

    case FM_PACKSFAILED:
        ShowError(hwnd, (wParam == ERROR_INVALID_DATA) ? IDS_PACKSDAMAGED : IDS_PACKSNOTLOADED, (LONG)wParam);
        return 0;

    case FM_LIBRARYCHANGED:
        _OnLibraryChanged();
        return 0;

    case FM_CATALOGCHANGED:
        _UpdateConnectionStatus();
        _OnLibraryChanged();
        if (!_viewSearch.IsLoadingCatalog())
        {
            _UpdateUpdatesStatus(TRUE);
            _viewMods.OnCatalogDone();
            _TellUpdates();
        }
        return 0;

    default:
        if (_tray.OnMessage(uMsg))
        {
            return 0;
        }
        break;
    }

    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}
